#include "config.h"

#include <gio/gio.h>
#include <glib/gi18n.h>
#include <stddef.h>

#include "cdos-layout-manager.h"
#include "cdos-power-dialog.h"
#include "cdos-screen-saver.h"
#include "cdos-session.h"
#include "cdos-start.h"
#include "cdos-util.h"

#define POWER_PATH "/org/freedesktop/Desktop"
#define POWER_INTERFACE "org.freedesktop.Desktop.PowerDialog"

typedef enum
{
    ACTION_NONE, ACTION_LOGOUT, ACTION_SWITCH_USER, ACTION_SUSPEND,
    ACTION_HIBERNATE, ACTION_REBOOT, ACTION_POWER_OFF, ACTION_LOCK
} PowerAction;

static const struct
{
    PowerAction id;
    const gchar *name;
    const gchar *icon;
    const gchar *label;
} actions[] = {
    { ACTION_LOCK, "ScreensaverLock", "found-system-screenlock", N_("Lock Screen") },
    { ACTION_SWITCH_USER, "SwitchUser", "found-system-switch-user", N_("Switch User") },
    { ACTION_SUSPEND, "Suspend", "found-system-suspend", N_("Suspend") },
    { ACTION_HIBERNATE, "Hibernate", "found-system-hibernate", N_("Hibernate") },
    { ACTION_LOGOUT, "Logout", "found-system-logout", N_("Logout") },
    { ACTION_REBOOT, "Reboot", "found-system-reboot", N_("Reboot") },
    { ACTION_POWER_OFF, "PowerOff", "found-system-power", N_("Power Off") },
};

typedef struct _CdosPowerDialogClass
{
    StWidgetClass parent_class;
} CdosPowerDialogClass;

struct _CdosPowerDialog
{
    StWidget parent_instance;
    gboolean active;
    gboolean modal;
    guint registration;
    GDBusNodeInfo *node;
    GDBusConnection *connection;
    ClutterActor *buttons;
    StLabel *message;
    ClutterActor *confirmation;
    ClutterActor *stage;
    ClutterActor *action_buttons[G_N_ELEMENTS (actions)];
    gboolean bus_request;
    /* Additional 4.0.5 actor and animation storage still under reconstruction. */
    guint8 reserved[164];
    PowerAction action;
    gboolean confirming;
};

G_DEFINE_TYPE (CdosPowerDialog, cdos_power_dialog, ST_TYPE_WIDGET)
G_STATIC_ASSERT (offsetof (CdosPowerDialog, active) == 0x28);
G_STATIC_ASSERT (offsetof (CdosPowerDialog, action) == 0x148);
G_STATIC_ASSERT (sizeof (CdosPowerDialog) == 336);

static CdosPowerDialog *dialog;

static const gchar power_xml[] =
    "<node name='" POWER_PATH "'><interface name='" POWER_INTERFACE "'>"
    "<method name='GetActionList'><arg name='actions' direction='out' type='as'/></method>"
    "<method name='Run'><arg name='timeout' direction='in' type='i'/>"
    "<arg name='action' direction='in' type='s'/><arg name='result' direction='out' type='b'/></method>"
    "<method name='ShowInhibitorDialog'><arg name='action' direction='in' type='s'/>"
    "<arg name='result' direction='out' type='b'/></method>"
    "<method name='ShowMessage'><arg name='message' direction='in' type='s'/></method>"
    "<method name='Cancel'><arg name='result' direction='out' type='b'/></method>"
    "<method name='IsActive'><arg name='result' direction='out' type='b'/></method>"
    "<signal name='Cancel'><arg name='action_name' type='s'/></signal>"
    "<signal name='Response'><arg name='action_name' type='s'/><arg name='enforce' type='b'/></signal>"
    "</interface></node>";

static const gchar *
action_name (PowerAction id)
{
    for (guint i = 0; i < G_N_ELEMENTS (actions); i++)
        if (actions[i].id == id)
            return actions[i].name;
    return NULL;
}

static PowerAction
parse_action (const gchar *name)
{
    for (guint i = 0; i < G_N_ELEMENTS (actions); i++)
        if (g_str_equal (actions[i].name, name) && cdos_is_valid_action (actions[i].id))
            return actions[i].id;
    return ACTION_NONE;
}

static void
close_dialog (CdosPowerDialog *self, gboolean notify)
{
    if (!self->active)
        return;

    const gchar *name = action_name (self->action);
    if (notify && name && self->connection)
        g_dbus_connection_emit_signal (self->connection, NULL, POWER_PATH, POWER_INTERFACE,
                                       "Cancel", g_variant_new ("(s)", name), NULL);

    self->active = FALSE;
    self->confirming = FALSE;
    if (self->modal)
    {
        self->modal = FALSE;
        cdos_pop_modal (CLUTTER_ACTOR (self), 0);
        cdos_layout_manager_remove_chrome (cdos_layout_manager_get_default (), CLUTTER_ACTOR (self));
    }
    clutter_actor_hide (CLUTTER_ACTOR (self));
}

static gboolean
show_dialog (CdosPowerDialog *self, PowerAction action)
{
    if (self->confirming)
        return FALSE;

    if (!self->active)
    {
        ClutterActor *actor = CLUTTER_ACTOR (self);
        if (!cdos_push_modal (actor, 0, META_MODAL_POINTER_ALREADY_GRABBED, CDOS_ACTION_MODE_SYSTEM_MODAL) &&
            !cdos_push_modal (actor, 0, 0, CDOS_ACTION_MODE_SYSTEM_MODAL))
            return FALSE;

        self->modal = TRUE;
        self->active = TRUE;
        cdos_layout_manager_add_chrome (cdos_layout_manager_get_default (), actor,
                                        AFFECT_INPUT_REGION | ABOVE_TOP_WINDOW_GROUP);
        clutter_actor_show (actor);
    }

    self->action = action;
    clutter_actor_hide (self->confirmation);
    clutter_actor_hide (CLUTTER_ACTOR (self->message));
    clutter_actor_show (self->buttons);
    clutter_actor_grab_key_focus (self->buttons);
    for (guint i = 0; i < G_N_ELEMENTS (actions); i++)
    {
        ClutterActor *button = self->action_buttons[i];
        if (cdos_is_valid_action (actions[i].id))
        {
            clutter_actor_show (button);
            if (actions[i].id == action)
                clutter_actor_grab_key_focus (button);
        }
        else
            clutter_actor_hide (button);
    }
    return TRUE;
}

static void
perform_action (CdosPowerDialog *self, gboolean force)
{
    PowerAction action = self->action;
    gboolean bus_request = self->bus_request;
    const gchar *name = action_name (action);
    if (!name || !cdos_is_valid_action (action))
        return;

    if (bus_request && self->connection)
        g_dbus_connection_emit_signal (self->connection, NULL, POWER_PATH, POWER_INTERFACE,
                                       "Response", g_variant_new ("(sb)", name, force), NULL);
    close_dialog (self, FALSE);
    if (bus_request)
        return;

    switch (action)
    {
    case ACTION_LOGOUT: cdos_session_logout (force ? 2 : 0); break;
    case ACTION_SWITCH_USER: cdos_util_spawn_command_line ("dm-tool switch-to-greeter"); break;
    case ACTION_SUSPEND: cdos_session_suspend (); break;
    case ACTION_HIBERNATE: cdos_session_hibernate (); break;
    case ACTION_REBOOT: cdos_session_reboot (); break;
    case ACTION_POWER_OFF: cdos_session_shutdown (); break;
    case ACTION_LOCK: cdos_screen_saver_lock (); break;
    default: break;
    }
}

static gboolean
show_inhibitors (CdosPowerDialog *self)
{
    g_auto(GStrv) inhibitors = cdos_session_get_inhibitors ();
    if (!inhibitors || !inhibitors[0])
        return FALSE;

    g_autoptr(GString) reasons = g_string_new (_("Some applications are preventing this action."));
    for (guint i = 0; inhibitors[i]; i++)
    {
        g_autoptr(CdosSessionInhibitor) inhibitor = cdos_session_inhibitor_new (inhibitors[i]);
        if (!inhibitor)
            continue;
        g_autofree gchar *app_id = cdos_session_inhibitor_get_app_id (inhibitor);
        g_autofree gchar *reason = cdos_session_inhibitor_get_reason (inhibitor);
        if (app_id || reason)
            g_string_append_printf (reasons, "\n%s%s%s", app_id ? app_id : "",
                                    app_id && reason ? ": " : "", reason ? reason : "");
    }

    self->confirming = TRUE;
    st_label_set_text (self->message, reasons->str);
    clutter_actor_show (CLUTTER_ACTOR (self->message));
    clutter_actor_hide (self->buttons);
    clutter_actor_show (self->confirmation);
    clutter_actor_grab_key_focus (clutter_actor_get_first_child (self->confirmation));
    return TRUE;
}

static void
action_clicked (StButton *button, gint mouse_button, CdosPowerDialog *self)
{
    if (!self->active || self->confirming)
        return;

    self->action = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "cdos-power-action"));
    if ((self->action == ACTION_REBOOT || self->action == ACTION_POWER_OFF) &&
        (cdos_session_get_inhibited_actions () & GSM_INHIBITOR_FLAG_LOGOUT) &&
        show_inhibitors (self))
        return;

    perform_action (self, FALSE);
}

static void
cancel_clicked (StButton *button, gint mouse_button, CdosPowerDialog *self)
{
    close_dialog (self, TRUE);
}

static void
force_clicked (StButton *button, gint mouse_button, CdosPowerDialog *self)
{
    perform_action (self, TRUE);
}

static gboolean
on_key_press (ClutterActor *actor, ClutterKeyEvent *event)
{
    CdosPowerDialog *self = (CdosPowerDialog *) actor;
    guint key = clutter_event_get_key_symbol ((ClutterEvent *) event);
    if (key == CLUTTER_KEY_Escape)
    {
        close_dialog (self, TRUE);
        return CLUTTER_EVENT_STOP;
    }

    if (!self->confirming &&
        (key == CLUTTER_KEY_Left || key == CLUTTER_KEY_Right || key == CLUTTER_KEY_Tab))
    {
        ClutterActor *focus = clutter_stage_get_key_focus (CLUTTER_STAGE (self->stage));
        gboolean backward = key == CLUTTER_KEY_Left;
        gint start = backward ? 0 : G_N_ELEMENTS (actions) - 1;
        for (guint i = 0; i < G_N_ELEMENTS (actions); i++)
            if (self->action_buttons[i] == focus)
                start = i;
        for (guint i = 1; i <= G_N_ELEMENTS (actions); i++)
        {
            guint delta = backward ? G_N_ELEMENTS (actions) - i : i;
            ClutterActor *button = self->action_buttons[(start + delta) % G_N_ELEMENTS (actions)];
            if (clutter_actor_is_visible (button))
            {
                clutter_actor_grab_key_focus (button);
                break;
            }
        }
        return CLUTTER_EVENT_STOP;
    }

    return CLUTTER_EVENT_PROPAGATE;
}

static void
handle_power_method (GDBusConnection *connection, const gchar *sender, const gchar *path,
                     const gchar *interface, const gchar *method, GVariant *parameters,
                     GDBusMethodInvocation *invocation, gpointer data)
{
    CdosPowerDialog *self = data;
    GVariant *reply = NULL;
    if (g_str_equal (method, "GetActionList"))
    {
        const gchar *names[G_N_ELEMENTS (actions) + 1] = { NULL };
        for (guint i = 0; i < G_N_ELEMENTS (actions); i++)
            names[i] = actions[i].name;
        reply = g_variant_new ("(^as)", names);
    }
    else if (g_str_equal (method, "IsActive"))
        reply = g_variant_new ("(b)", self->active);
    else if (g_str_equal (method, "Cancel"))
    {
        if (!self->confirming)
            close_dialog (self, FALSE);
        reply = g_variant_new ("(b)", !self->confirming);
    }
    else if (g_str_equal (method, "Run") || g_str_equal (method, "ShowInhibitorDialog"))
    {
        const gchar *name;
        gboolean show_inhibitor = g_str_equal (method, "ShowInhibitorDialog");
        if (show_inhibitor)
            g_variant_get (parameters, "(&s)", &name);
        else
        {
            gint timeout;
            g_variant_get (parameters, "(i&s)", &timeout, &name);
        }

        PowerAction action = parse_action (name);
        gboolean shown = (!show_inhibitor || action != ACTION_NONE) && show_dialog (self, action);
        if (shown)
        {
            self->bus_request = action != ACTION_NONE;
            if (show_inhibitor)
                show_inhibitors (self);
        }
        reply = g_variant_new ("(b)", shown);
    }
    else if (g_str_equal (method, "ShowMessage"))
    {
        const gchar *message;
        g_variant_get (parameters, "(&s)", &message);
        st_label_set_text (self->message, message);
        clutter_actor_show (CLUTTER_ACTOR (self->message));
        if (self->confirming)
        {
            self->confirming = FALSE;
            clutter_actor_hide (self->confirmation);
            clutter_actor_show (self->buttons);
        }
    }
    else
    {
        g_dbus_method_invocation_return_error (invocation, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD,
                                               "Unknown power dialog method %s", method);
        return;
    }
    g_dbus_method_invocation_return_value (invocation, reply);
}

static void
power_bus_ready (GObject *source, GAsyncResult *result, gpointer data)
{
    static const GDBusInterfaceVTable vtable = { .method_call = handle_power_method };
    CdosPowerDialog *self = data;
    g_autoptr(GError) error = NULL;
    self->connection = g_bus_get_finish (result, &error);
    if (self->connection)
        self->registration = g_dbus_connection_register_object (self->connection, POWER_PATH,
            self->node->interfaces[0], &vtable, self, NULL, &error);
    if (error)
        g_warning ("Power dialog D-Bus object: %s", error->message);
    g_object_unref (self);
}

static void
cdos_power_dialog_dispose (GObject *object)
{
    CdosPowerDialog *self = (CdosPowerDialog *) object;
    close_dialog (self, FALSE);
    if (self->registration)
    {
        g_dbus_connection_unregister_object (self->connection, self->registration);
        self->registration = 0;
    }
    g_clear_object (&self->connection);
    g_clear_pointer (&self->node, g_dbus_node_info_unref);
    G_OBJECT_CLASS (cdos_power_dialog_parent_class)->dispose (object);
}

static void
cdos_power_dialog_class_init (CdosPowerDialogClass *klass)
{
    G_OBJECT_CLASS (klass)->dispose = cdos_power_dialog_dispose;
    CLUTTER_ACTOR_CLASS (klass)->key_press_event = on_key_press;
}

static void
cdos_power_dialog_init (CdosPowerDialog *self)
{
    ClutterActor *actor = CLUTTER_ACTOR (self);
    self->stage = CLUTTER_ACTOR (cdos_global_get_stage (cdos_global_get ()));
    clutter_actor_add_constraint (actor, clutter_bind_constraint_new (self->stage, CLUTTER_BIND_ALL, 0));
    clutter_actor_set_layout_manager (actor, clutter_bin_layout_new (CLUTTER_BIN_ALIGNMENT_CENTER,
                                                                      CLUTTER_BIN_ALIGNMENT_CENTER));
    clutter_actor_set_background_color (actor, &(ClutterColor) { 0, 0, 0, 200 });
    clutter_actor_set_reactive (actor, TRUE);

    StWidget *content = st_box_layout_new ();
    st_box_layout_set_vertical (ST_BOX_LAYOUT (content), TRUE);
    st_widget_set_style_class_name (content, "pd-contents");
    clutter_actor_add_child (actor, CLUTTER_ACTOR (content));

    self->message = ST_LABEL (st_label_new (NULL));
    clutter_actor_add_child (CLUTTER_ACTOR (content), CLUTTER_ACTOR (self->message));
    self->buttons = CLUTTER_ACTOR (st_box_layout_new ());
    clutter_actor_add_child (CLUTTER_ACTOR (content), self->buttons);
    for (guint i = 0; i < G_N_ELEMENTS (actions); i++)
    {
        StWidget *button = st_button_new_with_label (_(actions[i].label));
        st_widget_set_can_focus (button, TRUE);
        clutter_actor_set_name (CLUTTER_ACTOR (button), actions[i].name);
        StWidget *parts = st_box_layout_new ();
        st_box_layout_set_vertical (ST_BOX_LAYOUT (parts), TRUE);
        StIcon *icon = ST_ICON (st_icon_new ());
        st_icon_set_icon_name (icon, actions[i].icon);
        st_icon_set_icon_size (icon, 48);
        clutter_actor_add_child (CLUTTER_ACTOR (parts), CLUTTER_ACTOR (icon));
        clutter_actor_add_child (CLUTTER_ACTOR (parts), CLUTTER_ACTOR (st_label_new (_(actions[i].label))));
        st_bin_set_child (ST_BIN (button), CLUTTER_ACTOR (parts));
        g_object_set_data (G_OBJECT (button), "cdos-power-action", GINT_TO_POINTER (actions[i].id));
        g_signal_connect (button, "clicked", G_CALLBACK (action_clicked), self);
        self->action_buttons[i] = CLUTTER_ACTOR (button);
        clutter_actor_add_child (self->buttons, self->action_buttons[i]);
    }

    self->confirmation = CLUTTER_ACTOR (st_box_layout_new ());
    clutter_actor_add_child (CLUTTER_ACTOR (content), self->confirmation);
    StWidget *cancel = st_button_new_with_label (_("Cancel"));
    StWidget *force = st_button_new_with_label (_("Continue"));
    st_widget_set_can_focus (cancel, TRUE);
    st_widget_set_can_focus (force, TRUE);
    g_signal_connect (cancel, "clicked", G_CALLBACK (cancel_clicked), self);
    g_signal_connect (force, "clicked", G_CALLBACK (force_clicked), self);
    clutter_actor_add_child (self->confirmation, CLUTTER_ACTOR (cancel));
    clutter_actor_add_child (self->confirmation, CLUTTER_ACTOR (force));
    clutter_actor_hide (actor);

    self->node = g_dbus_node_info_new_for_xml (power_xml, NULL);
    g_bus_get (G_BUS_TYPE_SESSION, NULL, power_bus_ready, g_object_ref (self));
}

CdosPowerDialog *
cdos_power_dialog_new (void)
{
    if (!dialog)
    {
        dialog = g_object_ref_sink (g_object_new (cdos_power_dialog_get_type (), NULL));
        g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &dialog);
    }
    return dialog;
}

CdosPowerDialog *
cdos_power_dialog_get (void)
{
    return dialog ? dialog : cdos_power_dialog_new ();
}

gboolean
cdos_power_dialog_run (gint action)
{
    CdosPowerDialog *self = cdos_power_dialog_get ();
    if (!show_dialog (self, action_name (action) && cdos_is_valid_action (action) ? action : ACTION_NONE))
        return FALSE;
    self->bus_request = FALSE;
    return TRUE;
}

gboolean
cdos_power_dialog_get_active (void)
{
    return cdos_power_dialog_get ()->active;
}
