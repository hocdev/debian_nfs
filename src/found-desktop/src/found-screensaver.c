/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <gio/gio.h>

static const char service[] = "org.freedesktop.ScreenSaver";
static const char object_path[] = "/org/freedesktop/ScreenSaver";

static GVariant *
call_screensaver (const char *method, GVariant *parameters, const GVariantType *reply_type)
{
        g_autoptr(GError) error = NULL;
        g_autoptr(GDBusConnection) connection = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
        if (connection == NULL) {
                g_warning ("Connecte screensaver dbus failed:%s", error->message);
                if (parameters != NULL)
                        g_variant_ref_sink (parameters);
                g_clear_pointer (&parameters, g_variant_unref);
                return NULL;
        }
        GVariant *reply = g_dbus_connection_call_sync (connection, service, object_path, service,
                method, parameters, reply_type, G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
        if (reply == NULL)
                g_warning ("Call screensaver '%s' failed:%s", method, error->message);
        return reply;
}

int
main (int argc, char **argv)
{
        gboolean lock = FALSE;
        gboolean active = FALSE;
        gboolean enabled = FALSE;
        gboolean help = FALSE;
        g_autofree char *password = NULL;
        const GOptionEntry entries[] = {
                { "lock", 'l', 0, G_OPTION_ARG_NONE, &lock, "Make the desktop screensaver lock", NULL },
                { "is-locked", 'i', 0, G_OPTION_ARG_NONE, &active, "Wether the desktop screensaver is locked now", NULL },
                { "lock-enabled", 'e', 0, G_OPTION_ARG_NONE, &enabled, "Wether the screensaver lock enabled", NULL },
                { "unlock", 'u', 0, G_OPTION_ARG_STRING, &password,
                  "Unlock the locked screensaver with password.", NULL },
                { "help", 'h', 0, G_OPTION_ARG_NONE, &help, "Show help options", NULL },
                { NULL }
        };
        g_autoptr(GOptionContext) context = g_option_context_new (NULL);
        g_option_context_set_summary (context, "Control the found desktop screensaver");
        g_option_context_add_main_entries (context, entries, NULL);

        if (!g_option_context_parse (context, &argc, &argv, NULL))
                help = TRUE;

        if (lock) {
                g_autoptr(GVariant) reply = call_screensaver ("Lock", NULL, G_VARIANT_TYPE_UNIT);
        } else if (active) {
                gboolean locked = FALSE;
                g_autoptr(GVariant) reply = call_screensaver ("GetActive", NULL, G_VARIANT_TYPE ("(b)"));
                if (reply != NULL)
                        g_variant_get (reply, "(b)", &locked);
                g_print ("%s\n", locked ? "true" : "false");
        } else if (enabled) {
                g_autoptr(GSettings) settings = g_settings_new ("org.cdos.desktop.screensaver");
                g_print ("%s\n", g_settings_get_boolean (settings, "lock-enabled") ? "true" : "false");
        } else if (password != NULL) {
                static const char *const status[] = {
                        "Unlocking...",
                        "The screensaver is not active.",
                        "Unlock screensaver failed: please check the password agin.",
                        "Unlock screensaver failed: only support auth by password mode."
                };
                int result = -1;
                g_autoptr(GVariant) reply = call_screensaver ("Unlock", g_variant_new ("(s)", password),
                                                            G_VARIANT_TYPE ("(i)"));
                if (reply != NULL)
                        g_variant_get (reply, "(i)", &result);
                g_print ("%s\n", (unsigned int) result < G_N_ELEMENTS (status) ?
                         status[result] : "Unknow error!");
        } else {
                help = TRUE;
        }

        if (help && !lock && !active && !enabled && password == NULL) {
                g_autofree char *usage = g_option_context_get_help (context, TRUE, NULL);
                g_print ("%s", usage);
        }
        return 0;
}
