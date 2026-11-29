/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <atk-bridge.h>
#include <gio/gio.h>
#include <glib/gi18n.h>
#include <signal.h>
#include <stdlib.h>

#define DESKTOP_VERSION "3.36.4"

extern GOptionContext *meta_get_option_context (void);
extern void meta_plugin_manager_set_plugin_type (GType plugin_type);
extern void meta_set_gnome_wm_keybindings (const char *keybindings);
extern void meta_init (void);
extern gboolean meta_get_replace_current_wm (void);
extern int meta_run (void);
extern void meta_quit (int exit_code);
extern gboolean cally_accessibility_init (void);
extern gboolean clutter_get_accessibility_enabled (void);

extern GType cdos_plugin_get_type (void);
extern void _cdos_global_init (const char *first_property, ...);
extern GObject *cdos_global_get (void);
extern void cdos_backtrace (void);

gboolean debug_mode;
gboolean debug_call;

static void
quit_desktop (int signal_number)
{
        meta_quit (0);
}

static void
log_backtrace (int signal_number)
{
        debug_mode = TRUE;
        cdos_backtrace ();
        _Exit (0);
}

static gboolean
show_version (const char *name, const char *value, gpointer data, GError **error)
{
        g_print ("Cdos %s\n", DESKTOP_VERSION);
        exit (0);
}

static void
desktop_name_lost (GDBusConnection *connection, const char *name, gpointer data)
{
        if (!meta_get_replace_current_wm ()) {
                g_printerr ("%s already exists on bus and --replace not specified\n", name);
                meta_quit (1);
        }
}

static void
desktop_log (const char *domain, GLogLevelFlags level, const char *message, gpointer data)
{
        if (!(level & (G_LOG_LEVEL_INFO | G_LOG_LEVEL_DEBUG)) || debug_mode)
                g_log_default_handler (domain, level, message, data);
}

int
main (int argc, char **argv)
{
        const GOptionEntry options[] = {
                { "version", 0, G_OPTION_FLAG_NO_ARG, G_OPTION_ARG_CALLBACK, show_version, N_("Print version"), NULL },
                { "debug-backtrace", 'b', 0, G_OPTION_ARG_NONE, &debug_mode, N_("print verbose debug message"), NULL },
                { "debug-function-call", 'f', 0, G_OPTION_ARG_NONE, &debug_call, N_("Print function call stack when crashed."), NULL },
                { NULL }
        };
        const char *const domains[] = { "GLib", "GLib-GObject", "GLib-GIO", "GThread", "Pango",
                "Clutter", "Mutter", "libnm", "AccountsService", "Bluetooth" };

        bindtextdomain ("found-desktop", "/usr/share/locale");
        bind_textdomain_codeset ("found-desktop", "UTF-8");
        textdomain ("found-desktop");
        g_setenv ("GDK_SCALE", "1", TRUE);
        g_setenv ("QT_XCB_NO_XI2_MOUSE", "1", TRUE);

        g_autoptr(GOptionContext) context = meta_get_option_context ();
        g_option_context_add_main_entries (context, options, "found-desktop");
        g_autoptr(GError) error = NULL;
        if (!g_option_context_parse (context, &argc, &argv, &error)) {
                g_printerr ("%s: %s\n", argv[0], error->message);
                return 1;
        }
        g_clear_pointer (&context, g_option_context_free);
        if (debug_mode)
                g_setenv ("GALLIUM_HUD", ".x1600.y220GTT-usage,VRAM-usage,fps", TRUE);
        if (debug_call)
                signal (SIGSEGV, log_backtrace);
        for (guint i = 0; i < G_N_ELEMENTS (domains); i++)
                g_log_set_handler (domains[i], G_LOG_LEVEL_MASK, desktop_log, NULL);

        meta_plugin_manager_set_plugin_type (cdos_plugin_get_type ());
        meta_set_gnome_wm_keybindings ("Gnome");
        g_setenv ("CDOS_VERSION", DESKTOP_VERSION, TRUE);
        g_setenv ("NO_AT_BRIDGE", "1", TRUE);
        meta_init ();
        g_unsetenv ("NO_AT_BRIDGE");

        g_autoptr(GDBusConnection) session = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
        if (session == NULL) {
                g_warning ("Could not connect to the session bus: %s", error->message);
                return 1;
        }

        GBusNameOwnerFlags flags = G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT;
        if (meta_get_replace_current_wm ())
                flags |= G_BUS_NAME_OWNER_FLAGS_REPLACE;
        guint desktop = g_bus_own_name_on_connection (session, "org.freedesktop.Desktop", flags,
                NULL, desktop_name_lost, NULL, NULL);
        guint notifications = g_bus_own_name_on_connection (session, "org.freedesktop.Notifications",
                G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL);

        cally_accessibility_init ();
        if (clutter_get_accessibility_enabled ())
                atk_bridge_adaptor_init (NULL, NULL);
        else
                g_debug ("Accessibility: clutter has no accessibility enabled skipping the atk-bridge load");
        _cdos_global_init (NULL);
        g_unsetenv ("GDK_SCALE");
        signal (SIGQUIT, quit_desktop);

        int result = meta_run ();
        if (g_getenv ("CDOS_ENABLE_CLEANUP") != NULL) {
                g_printerr ("Doing final cleanup...\n");
                g_object_unref (cdos_global_get ());
        }
        g_bus_unown_name (notifications);
        g_bus_unown_name (desktop);
        return result;
}
