/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <atspi/atspi.h>
#include <gio/gio.h>

#include "cdos-settings-plugin.h"

#define KEYBOARD_BUS_NAME "org.gnome.Caribou.Keyboard"
#define KEYBOARD_OBJECT_PATH "/org/gnome/Caribou/Keyboard"
#define SCREEN_KEYBOARD_KEY "screen-keyboard-enabled"
#define AUTO_HIDE_KEY "auto-hide"

static const gchar *const keyboard_events[] = {
        "object:state-changed:focused",
        "object:text-changed:insert",
        "object:text-changed:delete",
        "object:text-caret-moved"
};

typedef struct {
        GObject parent;
        GSettings *applications;
        GSettings *keyboard;
        GDBusProxy *proxy;
        GCancellable *pending_proxy;
        AtspiEventListener *listener;
        AtspiAccessible *focused;
        AtspiRect *cursor;
        guint start_id;
        guint cursor_id;
        gboolean auto_hide;
} CsdA11yKeyboardManager;

typedef GObjectClass CsdA11yKeyboardManagerClass;

G_DEFINE_TYPE (CsdA11yKeyboardManager, csd_a11y_keyboard_manager, G_TYPE_OBJECT)

static gboolean
keyboard_is_visible (CsdA11yKeyboardManager *manager)
{
        g_autoptr(GVariant) enabled = g_dbus_proxy_get_cached_property (manager->proxy, "Enabled");

        return enabled != NULL && g_variant_get_boolean (enabled);
}

static void
clear_cursor (CsdA11yKeyboardManager *manager)
{
        g_clear_handle_id (&manager->cursor_id, g_source_remove);
        g_clear_pointer (&manager->cursor, g_free);
}

static gboolean
send_cursor_location (gpointer data)
{
        CsdA11yKeyboardManager *manager = data;
        const AtspiRect *rect = manager->cursor;

        manager->cursor_id = 0;
        g_dbus_proxy_call (manager->proxy, "SetCursorLocation",
                           g_variant_new ("(iiii)", rect->x, rect->y, rect->width, rect->height),
                           G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
        return G_SOURCE_REMOVE;
}

static void
update_cursor (CsdA11yKeyboardManager *manager, AtspiAccessible *source, gint offset)
{
        g_autoptr(GError) error = NULL;
        g_autofree AtspiRect *rect = NULL;
        AtspiText *text = atspi_accessible_get_text_iface (source);

        if (text == NULL)
                return;

        rect = atspi_text_get_character_extents (text, offset, ATSPI_COORD_TYPE_SCREEN, &error);
        g_object_unref (text);
        if (error != NULL) {
                g_warning ("on_event: %s", error->message);
                return;
        }

        if (rect == NULL || (manager->cursor != NULL && manager->cursor->y == rect->y))
                return;

        g_debug ("text coord: %d %d %d %d", rect->x, rect->y, rect->width, rect->height);
        clear_cursor (manager);
        manager->cursor = g_steal_pointer (&rect);
        manager->cursor_id = g_timeout_add (100, send_cursor_location, manager);
}

static void
handle_keyboard_event (AtspiEvent *event, CsdA11yKeyboardManager *manager)
{
        g_autofree gchar *name = NULL;
        g_autoptr(GObject) application = NULL;
        g_autoptr(GObject) states = NULL;
        AtspiAccessible *source = event->source;
        AtspiStateSet *state_set;
        gboolean show = FALSE;
        gboolean update_for_focus = FALSE;

        if (manager->proxy == NULL || source == NULL)
                return;

        application = G_OBJECT (atspi_accessible_get_application (source, NULL));
        if (application == NULL)
                return;

        name = atspi_accessible_get_name (ATSPI_ACCESSIBLE (application), NULL);
        if (g_strcmp0 (name, "cdos-desktop") == 0)
                return;

        if (g_str_has_suffix (event->type, ":focused")) {
                if (event->detail1 != 0) {
                        g_set_object (&manager->focused, source);
                        states = G_OBJECT (atspi_accessible_get_state_set (source));
                        state_set = (AtspiStateSet *) states;
                        show = atspi_accessible_get_role (source, NULL) == ATSPI_ROLE_TERMINAL ||
                               (state_set != NULL && atspi_state_set_contains (state_set, ATSPI_STATE_EDITABLE));
                        update_for_focus = !show;
                } else {
                        g_clear_object (&manager->focused);
                        update_for_focus = TRUE;
                }
        } else if (g_str_has_suffix (event->type, ":insert") ||
                   g_str_has_suffix (event->type, ":delete") ||
                   g_str_has_suffix (event->type, ":text-caret-moved")) {
                if (G_OBJECT (manager->focused) != application)
                        return;
                show = !keyboard_is_visible (manager);
        }

        if (update_for_focus && manager->auto_hide) {
                if (keyboard_is_visible (manager))
                        g_dbus_proxy_call (manager->proxy, "Hide",
                                           g_variant_new ("(u)", (guint32) (g_get_real_time () / 1000)),
                                           G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
                clear_cursor (manager);
                return;
        }

        if (show) {
                g_dbus_proxy_call (manager->proxy, "Show",
                                   g_variant_new ("(u)", (guint32) (g_get_real_time () / 1000)),
                                   G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
        } else {
                if (states == NULL)
                        states = G_OBJECT (atspi_accessible_get_state_set (source));
                state_set = (AtspiStateSet *) states;
                if (state_set == NULL || !atspi_state_set_contains (state_set, ATSPI_STATE_FOCUSED))
                        return;
        }

        update_cursor (manager, source, event->detail1);
}

static void
on_event (AtspiEvent *event, gpointer data)
{
        handle_keyboard_event (event, data);
        g_boxed_free (ATSPI_TYPE_EVENT, event);
}

static void
on_keyboard_proxy_ready (GObject *source, GAsyncResult *result, gpointer data)
{
        GWeakRef *weak_manager = data;
        g_autoptr(GObject) object = g_weak_ref_get (weak_manager);
        g_autoptr(GError) error = NULL;
        g_autoptr(GDBusProxy) proxy = g_dbus_proxy_new_for_bus_finish (result, &error);
        CsdA11yKeyboardManager *manager = (CsdA11yKeyboardManager *) object;

        g_weak_ref_clear (weak_manager);
        g_free (weak_manager);
        if (manager == NULL || g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                return;

        g_clear_object (&manager->pending_proxy);
        if (error != NULL) {
                g_message ("%s: %s", G_STRFUNC, error->message);
                return;
        }

        manager->proxy = g_steal_pointer (&proxy);
        if (atspi_init () == 2) {
                g_message ("%s: Create a11y bus failed", G_STRFUNC);
                return;
        }

        manager->listener = atspi_event_listener_new (on_event, manager, NULL);
        for (guint i = 0; i < G_N_ELEMENTS (keyboard_events); i++)
                atspi_event_listener_register (manager->listener, keyboard_events[i], NULL);
}

static void
disconnect_keyboard (CsdA11yKeyboardManager *manager)
{
        if (manager->pending_proxy != NULL) {
                g_cancellable_cancel (manager->pending_proxy);
                g_clear_object (&manager->pending_proxy);
        }
        if (manager->listener != NULL) {
                for (guint i = 0; i < G_N_ELEMENTS (keyboard_events); i++)
                        atspi_event_listener_deregister (manager->listener, keyboard_events[i], NULL);
                g_clear_object (&manager->listener);
        }
        clear_cursor (manager);
        g_clear_object (&manager->focused);
        g_clear_object (&manager->proxy);
}

static void
screen_keyboard_changed (GSettings *settings, gchar *key, gpointer data)
{
        CsdA11yKeyboardManager *manager = data;
        GWeakRef *weak_manager;

        if (!g_settings_get_boolean (settings, SCREEN_KEYBOARD_KEY)) {
                disconnect_keyboard (manager);
                return;
        }
        if (manager->proxy != NULL || manager->pending_proxy != NULL)
                return;

        manager->pending_proxy = g_cancellable_new ();
        weak_manager = g_new (GWeakRef, 1);
        g_weak_ref_init (weak_manager, manager);
        g_dbus_proxy_new_for_bus (G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START,
                                  NULL, KEYBOARD_BUS_NAME, KEYBOARD_OBJECT_PATH, KEYBOARD_BUS_NAME,
                                  manager->pending_proxy, on_keyboard_proxy_ready, weak_manager);
}

static void
auto_hide_changed (GSettings *settings, gchar *key, gpointer data)
{
        CsdA11yKeyboardManager *manager = data;

        manager->auto_hide = g_settings_get_boolean (settings, AUTO_HIDE_KEY);
}

static gboolean
start_keyboard (gpointer data)
{
        CsdA11yKeyboardManager *manager = data;

        g_debug ("Starting a11y_keyboard manager");
        manager->start_id = 0;
        manager->applications = g_settings_new ("org.cdos.desktop.a11y.applications");
        manager->keyboard = g_settings_new ("org.cdos.keyboard");
        g_signal_connect (manager->applications, "changed::" SCREEN_KEYBOARD_KEY,
                          G_CALLBACK (screen_keyboard_changed), manager);
        g_signal_connect (manager->keyboard, "changed::" AUTO_HIDE_KEY,
                          G_CALLBACK (auto_hide_changed), manager);
        auto_hide_changed (manager->keyboard, NULL, manager);
        screen_keyboard_changed (manager->applications, NULL, manager);
        return G_SOURCE_REMOVE;
}

gboolean
csd_a11y_keyboard_manager_start (CsdA11yKeyboardManager *manager, GError **error)
{
        if (manager->applications == NULL && manager->start_id == 0)
                manager->start_id = g_idle_add (start_keyboard, manager);

        return TRUE;
}

static void
stop_keyboard (CsdA11yKeyboardManager *manager)
{
        g_clear_handle_id (&manager->start_id, g_source_remove);
        disconnect_keyboard (manager);
        g_clear_object (&manager->applications);
        g_clear_object (&manager->keyboard);
}

void
csd_a11y_keyboard_manager_stop (CsdA11yKeyboardManager *manager)
{
        g_debug ("Stopping a11y_keyboard manager");
        stop_keyboard (manager);
}

static void
csd_a11y_keyboard_manager_dispose (GObject *object)
{
        stop_keyboard ((CsdA11yKeyboardManager *) object);
        G_OBJECT_CLASS (csd_a11y_keyboard_manager_parent_class)->dispose (object);
}

static void
csd_a11y_keyboard_manager_class_init (CsdA11yKeyboardManagerClass *klass)
{
        G_OBJECT_CLASS (klass)->dispose = csd_a11y_keyboard_manager_dispose;
}

static void
csd_a11y_keyboard_manager_init (CsdA11yKeyboardManager *manager)
{
}

CsdA11yKeyboardManager *
csd_a11y_keyboard_manager_new (void)
{
        static CsdA11yKeyboardManager *manager;

        if (manager != NULL)
                return g_object_ref (manager);

        manager = g_object_new (csd_a11y_keyboard_manager_get_type (), NULL);
        g_object_add_weak_pointer (G_OBJECT (manager), (gpointer *) &manager);
        return manager;
}

typedef struct {
        CdosSettingsPlugin parent;
        CsdA11yKeyboardManager *manager;
} CsdA11yKeyboardPlugin;

typedef CdosSettingsPluginClass CsdA11yKeyboardPluginClass;

CDOS_SETTINGS_PLUGIN_REGISTER (CsdA11yKeyboardPlugin, csd_a11y_keyboard_plugin)

static void
csd_a11y_keyboard_plugin_init (CsdA11yKeyboardPlugin *plugin)
{
        g_debug ("CsdA11yKeyboardPlugin initializing");
        plugin->manager = csd_a11y_keyboard_manager_new ();
}

static void
csd_a11y_keyboard_plugin_finalize (GObject *object)
{
        CsdA11yKeyboardPlugin *plugin = (CsdA11yKeyboardPlugin *) object;

        g_debug ("CsdA11yKeyboardPlugin finalizing");
        g_clear_object (&plugin->manager);
        G_OBJECT_CLASS (csd_a11y_keyboard_plugin_parent_class)->finalize (object);
}

static void
activate_keyboard_plugin (CdosSettingsPlugin *plugin)
{
        g_autoptr(GError) error = NULL;

        g_debug ("Activating a11y_keyboard plugin");
        if (!csd_a11y_keyboard_manager_start (((CsdA11yKeyboardPlugin *) plugin)->manager, &error))
                g_warning ("Unable to start a11y_keyboard manager: %s", error->message);
}

static void
deactivate_keyboard_plugin (CdosSettingsPlugin *plugin)
{
        g_debug ("Deactivating a11y_keyboard plugin");
        csd_a11y_keyboard_manager_stop (((CsdA11yKeyboardPlugin *) plugin)->manager);
}

static void
csd_a11y_keyboard_plugin_class_init (CsdA11yKeyboardPluginClass *klass)
{
        G_OBJECT_CLASS (klass)->finalize = csd_a11y_keyboard_plugin_finalize;
        klass->activate = activate_keyboard_plugin;
        klass->deactivate = deactivate_keyboard_plugin;
}
