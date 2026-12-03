#include "config.h"

#include <gio/gio.h>
#include <meta/meta-workspace-manager.h>

#include "cdos-app-system.h"
#include "cdos-appswitcher-private.h"
#include "cdos-coverflow-switcher.h"
#include "cdos-dbus.h"
#include "cdos-monitor-switcher.h"
#include "cdos-window-manager.h"

/* Exported by the installed Mutter 6 library. */
void meta_workspace_manager_show_desktop (MetaWorkspaceManager *manager, guint32 timestamp);
void meta_workspace_manager_unshow_desktop (MetaWorkspaceManager *manager);

#define DESKTOP_PATH "/org/freedesktop/Desktop"
#define DESKTOP_INTERFACE "org.freedesktop.Desktop"

static const gchar desktop_xml[] =
    "<node><interface name='" DESKTOP_INTERFACE "'>"
    "<method name='OverviewToggleSetEnable'><arg name='enable' direction='in' type='b'/></method>"
    "<method name='OverviewToggleGetEnable'><arg name='enable' direction='out' type='b'/></method>"
    "<method name='OverviewToggle'/>"
    "<method name='AppSwitcherSetEnable'><arg name='enable' direction='in' type='b'/></method>"
    "<method name='AppSwitcherGetEnable'><arg name='enable' direction='out' type='b'/></method>"
    "<method name='AppSwitcher'><arg name='action' direction='in' type='i'/>"
    "<arg name='reverse' direction='in' type='b'/></method>"
    "<method name='RunMonitorSwitchDialog'/>"
    "<method name='ShowDesktop'><arg name='mode' direction='in' type='b'/></method>"
    "<method name='Notifications'><arg name='action' direction='in' type='i'/></method>"
    "<method name='SwitchWorkspace'><arg name='action' direction='in' type='i'/></method>"
    "<method name='PanelToggle'><arg name='visible' direction='out' type='b'/></method>"
    "<method name='SetPanelVisible'><arg name='visible' direction='in' type='b'/></method>"
    "<method name='GetPanelVisible'><arg name='visible' direction='out' type='b'/></method>"
    "<signal name='AppAdded'><arg name='app' type='s'/></signal>"
    "<signal name='AppRemoved'><arg name='app' type='s'/></signal>"
    "</interface></node>";

typedef struct _CdosDbusClass
{
    GObjectClass parent_class;
} CdosDbusClass;

typedef struct
{
    GDBusNodeInfo *node;
    GDBusConnection *connection;
    AppSwitcher *switcher;
    guint registration;
} CdosDbusPrivate;

struct _CdosDbus
{
    GObject parent_instance;
    CdosDbusPrivate *priv;
};

G_DEFINE_TYPE_WITH_PRIVATE (CdosDbus, cdos_dbus, G_TYPE_OBJECT)

static guint activate_signal;

static void
switcher_destroyed (ClutterActor *actor, CdosDbus *self)
{
    self->priv->switcher = NULL;
}

static void
run_app_switcher (CdosDbus *self, gint action, gboolean reverse)
{
    if (!cdos_appswitcher_get_enable ())
        return;

    AppSwitcher *switcher = self->priv->switcher;
    if (!switcher && action >= 0)
    {
        switcher = cdos_coverflow_switcher_new (NULL);
        if (!switcher)
            return;
        self->priv->switcher = switcher;
        g_signal_connect_object (switcher->actor, "destroy", G_CALLBACK (switcher_destroyed), self, 0);
    }

    if (switcher && action == 1)
    {
        if (reverse)
            appswitcher_previous (switcher);
        else
            appswitcher_next (switcher);
    }
    else if (switcher && action == -1)
        appswitcher_activate_selected (NULL, NULL, switcher);
}

static void
switch_workspace (gint action)
{
    CdosGlobal *shell = cdos_global_get ();
    if (cdos_global_has_modal (shell))
        return;

    MetaWorkspaceManager *manager = cdos_global_get_workspace_manager (shell);
    gint previous = meta_workspace_manager_get_active_workspace_index (manager);
    if (action == 1)
        cdos_wm_action_move_workspace_right ();
    else if (action == -1)
        cdos_wm_action_move_workspace_left ();

    if (previous != meta_workspace_manager_get_active_workspace_index (manager))
        show_workspace_OSD (cdos_global_get_display (shell));
}

static void
handle_desktop_method (GDBusConnection *connection, const gchar *sender, const gchar *path,
                       const gchar *interface, const gchar *method, GVariant *parameters,
                       GDBusMethodInvocation *invocation, gpointer data)
{
    CdosDbus *self = data;
    GVariant *reply = NULL;
    gboolean enabled;
    gint action;

    if (g_str_equal (method, "OverviewToggle"))
        cdos_overview_toggle (cdos_overview_get ());
    else if (g_str_equal (method, "OverviewToggleSetEnable"))
    {
        g_variant_get (parameters, "(b)", &enabled);
        cdos_overview_set_enable (cdos_overview_get (), enabled);
    }
    else if (g_str_equal (method, "OverviewToggleGetEnable"))
        reply = g_variant_new ("(b)", cdos_overview_get_enable (cdos_overview_get ()));
    else if (g_str_equal (method, "AppSwitcherSetEnable"))
    {
        g_variant_get (parameters, "(b)", &enabled);
        cdos_appswitcher_set_enable (enabled);
    }
    else if (g_str_equal (method, "AppSwitcherGetEnable"))
        reply = g_variant_new ("(b)", cdos_appswitcher_get_enable ());
    else if (g_str_equal (method, "AppSwitcher"))
    {
        gboolean reverse;
        g_variant_get (parameters, "(ib)", &action, &reverse);
        run_app_switcher (self, action, reverse);
    }
    else if (g_str_equal (method, "RunMonitorSwitchDialog"))
    {
        CdosMonitorSwitcher *switcher = cdos_monitor_switcher_get_default ();
        cdos_monitor_switcher_close (switcher);
        cdos_monitor_switcher_show (switcher);
    }
    else if (g_str_equal (method, "ShowDesktop"))
    {
        CdosGlobal *shell = cdos_global_get ();
        MetaWorkspaceManager *manager = cdos_global_get_workspace_manager (shell);
        g_variant_get (parameters, "(b)", &enabled);
        if (enabled)
            meta_workspace_manager_show_desktop (manager, cdos_global_get_current_time (shell));
        else
            meta_workspace_manager_unshow_desktop (manager);
    }
    else if (g_str_equal (method, "Notifications"))
    {
        g_variant_get (parameters, "(i)", &action);
        g_signal_emit (self, activate_signal, 0, "notifications", action == 1 ? "open" : "close");
    }
    else if (g_str_equal (method, "SwitchWorkspace"))
    {
        g_variant_get (parameters, "(i)", &action);
        switch_workspace (action);
    }
    else if (g_str_equal (method, "PanelToggle") || g_str_equal (method, "SetPanelVisible") ||
             g_str_equal (method, "GetPanelVisible"))
    {
        CdosPanel *panel = cdos_ui_plugin_get_panel ();
        gboolean hidden = cdos_panel_get_hidden (panel);
        if (g_str_equal (method, "SetPanelVisible"))
            g_variant_get (parameters, "(b)", &enabled);
        else
        {
            enabled = hidden;
            reply = g_variant_new ("(b)", hidden);
        }

        if (!g_str_equal (method, "GetPanelVisible"))
        {
            if (enabled)
                cdos_panel_enable (panel);
            else
                cdos_panel_disable (panel, 500);
        }
    }
    else
    {
        g_dbus_method_invocation_return_error (invocation, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD,
                                               "Unknown desktop method %s", method);
        return;
    }
    g_dbus_method_invocation_return_value (invocation, reply);
}

static const GDBusInterfaceVTable desktop_vtable = { .method_call = handle_desktop_method };

static void
application_removed (CdosAppSystem *system, const gchar *app_id, CdosDbus *self)
{
    if (self->priv->connection && app_id)
        g_dbus_connection_emit_signal (self->priv->connection, NULL, DESKTOP_PATH, DESKTOP_INTERFACE,
                                       "AppRemoved", g_variant_new ("(s)", app_id), NULL);
}

static void
application_installed (CdosAppSystem *system, CdosApp *app, CdosDbus *self)
{
    const gchar *app_id = app ? cdos_app_get_id (app) : NULL;
    if (self->priv->connection && app_id)
        g_dbus_connection_emit_signal (self->priv->connection, NULL, DESKTOP_PATH, DESKTOP_INTERFACE,
                                       "AppAdded", g_variant_new ("(s)", app_id), NULL);
}

static void
desktop_bus_ready (GObject *source, GAsyncResult *result, gpointer data)
{
    CdosDbus *self = data;
    CdosDbusPrivate *priv = self->priv;
    g_autoptr(GError) error = NULL;
    priv->connection = g_bus_get_finish (result, &error);

    if (priv->connection)
        priv->registration = g_dbus_connection_register_object (priv->connection, DESKTOP_PATH,
            priv->node->interfaces[0], &desktop_vtable, self, NULL, &error);
    if (error)
        g_warning ("Desktop D-Bus object: %s", error->message);
    g_object_unref (self);
}

static void
cdos_dbus_dispose (GObject *object)
{
    CdosDbus *self = (CdosDbus *) object;
    CdosDbusPrivate *priv = self->priv;
    if (priv->registration)
    {
        g_dbus_connection_unregister_object (priv->connection, priv->registration);
        priv->registration = 0;
    }
    g_clear_object (&priv->connection);
    g_clear_pointer (&priv->node, g_dbus_node_info_unref);
    G_OBJECT_CLASS (cdos_dbus_parent_class)->dispose (object);
}

static void
cdos_dbus_class_init (CdosDbusClass *klass)
{
    G_OBJECT_CLASS (klass)->dispose = cdos_dbus_dispose;
    activate_signal = g_signal_new ("activate", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                    0, NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_STRING, G_TYPE_STRING);
}

static void
cdos_dbus_init (CdosDbus *self)
{
    self->priv = cdos_dbus_get_instance_private (self);
    self->priv->node = g_dbus_node_info_new_for_xml (desktop_xml, NULL);
    g_bus_get (G_BUS_TYPE_SESSION, NULL, desktop_bus_ready, g_object_ref (self));

    CdosAppSystem *apps = cdos_app_system_get_default ();
    g_signal_connect_object (apps, "installed-changed", G_CALLBACK (application_installed), self, 0);
    g_signal_connect_object (apps, "removed-changed", G_CALLBACK (application_removed), self, 0);
}

CdosDbus *
cdos_dbus_get_default (void)
{
    static CdosDbus *instance;
    if (!instance)
        instance = g_object_new (cdos_dbus_get_type (), NULL);
    return instance;
}
