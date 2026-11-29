/* SPDX-License-Identifier: GPL-2.0-or-later */
#define G_LOG_DOMAIN "-plugin"

#include "config.h"

#include <gio/gio.h>
#include <stdio.h>
#include <unistd.h>

#define SERVICE "org.freedesktop.SettingsDaemon.Privacy"
#define OBJECT_PATH "/org/freedesktop/SettingsDaemon/Privacy"
#define CAMERA_INTERFACE SERVICE ".Camera"
#define CAMERA_CONFIG "/etc/modprobe.d/blacklist.conf"
#define CAMERA_HELPER LIBEXECDIR "/privacy.sh"
#define CAMERA_CLOSE_HELPER LIBEXECDIR "/privacy-close-camera.sh"

static const char introspection_xml[] =
    "<node>"
    "  <interface name='" CAMERA_INTERFACE "'>"
    "    <property name='Disabled' type='b' access='read'/>"
    "    <method name='SetDisabled'>"
    "      <arg type='b' name='disable' direction='in'/>"
    "      <arg type='b' name='ret' direction='out'/>"
    "    </method>"
    "    <signal name='DisabledStatusChanged'>"
    "      <arg type='b' name='disabled'/>"
    "    </signal>"
    "  </interface>"
    "</node>";

typedef struct {
    GDBusNodeInfo *introspection;
    GDBusConnection *connection;
    guint registration;
} PrivacyService;

static gboolean
read_camera_disabled (void)
{
    FILE *config = fopen (CAMERA_CONFIG, "r");
    if (config == NULL) {
        g_warning ("failed to open %s", CAMERA_CONFIG);
        return FALSE;
    }

    char line[100];
    gboolean disabled = FALSE;
    while (fgets (line, sizeof line, config) != NULL) {
        if (g_str_has_prefix (line, "blacklist uvcvideo")) {
            disabled = TRUE;
            break;
        }
    }
    fclose (config);
    g_debug ("read_camera_disabled_status: %d", disabled);
    return disabled;
}

static gboolean
set_camera_disabled (GDBusConnection *connection, gboolean disabled)
{
    if (access (CAMERA_HELPER, F_OK) != 0) {
        if (disabled && access (CAMERA_CLOSE_HELPER, F_OK) == 0)
            g_spawn_command_line_async (CAMERA_CLOSE_HELPER, NULL);
        return FALSE;
    }

    char *command[] = { CAMERA_HELPER, disabled ? "disable" : "enable", NULL };
    int status;
    g_autoptr(GError) error = NULL;
    if (!g_spawn_sync (NULL, command, NULL, 0, NULL, NULL, NULL, NULL, &status, &error) ||
        !g_spawn_check_wait_status (status, &error)) {
        g_warning ("failed to disable camera: %s", error->message);
        return FALSE;
    }

    if (!g_dbus_connection_emit_signal (connection, SERVICE, OBJECT_PATH, CAMERA_INTERFACE,
                                        "DisabledStatusChanged", g_variant_new ("(b)", disabled), &error))
        g_warning ("failed to emit Changed: %s", error->message);
    return TRUE;
}

static GVariant *
get_property (GDBusConnection *connection, const char *sender, const char *path,
              const char *interface, const char *property, GError **error, gpointer data)
{
    if (g_str_equal (interface, CAMERA_INTERFACE) && g_str_equal (property, "Disabled"))
        return g_variant_new_boolean (read_camera_disabled ());

    g_set_error (error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_PROPERTY,
                 "No such interface: %s or property %s", interface, property);
    return NULL;
}

static void
handle_method (GDBusConnection *connection, const char *sender, const char *path,
               const char *interface, const char *method, GVariant *parameters,
               GDBusMethodInvocation *invocation, gpointer data)
{
    gboolean result = FALSE;
    if (g_str_equal (interface, CAMERA_INTERFACE) && g_str_equal (method, "SetDisabled")) {
        gboolean disabled;
        g_variant_get (parameters, "(b)", &disabled);
        result = set_camera_disabled (connection, disabled);
    }

    g_debug ("Calling method '%s.%s' for Privacy, result is %d", interface, method, result);
    g_dbus_method_invocation_return_value (invocation, g_variant_new ("(b)", result));
}

static void
on_bus_acquired (GDBusConnection *connection, const char *name, gpointer data)
{
    static const GDBusInterfaceVTable vtable = {
        .method_call = handle_method,
        .get_property = get_property
    };
    PrivacyService *service = data;
    g_autoptr(GError) error = NULL;

    service->registration = g_dbus_connection_register_object (
        connection, OBJECT_PATH, service->introspection->interfaces[0],
        &vtable, NULL, NULL, &error);
    if (service->registration == 0) {
        g_warning ("Could not register Privacy service: %s", error->message);
        return;
    }

    service->connection = g_object_ref (connection);
    g_debug ("registe id = %u", service->registration);
}

static void
on_name_acquired (GDBusConnection *connection, const char *name, gpointer data)
{
    g_debug ("Acquired the name %s", name);
}

static void
on_name_lost (GDBusConnection *connection, const char *name, gpointer data)
{
    g_debug ("Lost the name %s", name);
}

static gboolean
quit_on_timeout (gpointer loop)
{
    g_debug ("Doing timed exit");
    g_main_loop_quit (loop);
    return G_SOURCE_REMOVE;
}

int
main (void)
{
    g_autoptr(GDBusNodeInfo) introspection = g_dbus_node_info_new_for_xml (introspection_xml, NULL);
    g_autoptr(GMainLoop) loop = g_main_loop_new (NULL, FALSE);
    PrivacyService service = { .introspection = introspection };

    guint owner = g_bus_own_name (
        G_BUS_TYPE_SYSTEM, SERVICE,
        G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT | G_BUS_NAME_OWNER_FLAGS_REPLACE,
        on_bus_acquired, on_name_acquired, on_name_lost, &service, NULL);

    g_timeout_add_seconds (60, quit_on_timeout, loop);
    g_main_loop_run (loop);

    g_bus_unown_name (owner);
    if (service.registration != 0) {
        g_dbus_connection_unregister_object (service.connection, service.registration);
        g_object_unref (service.connection);
    }
    return 0;
}
