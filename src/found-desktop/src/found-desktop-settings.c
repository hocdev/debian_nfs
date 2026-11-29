/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <gio/gio.h>

int
main (int argc, char **argv)
{
        int type = 0;
        int mode = -1;
        gboolean help = FALSE;
        const GOptionEntry entries[] = {
                { "type", 't', 0, G_OPTION_ARG_INT, &type,
                  "Set the setings type, 0-user, 1-system, 2-both, 0 is the default.", NULL },
                { "mode", 'm', 0, G_OPTION_ARG_INT, &mode,
                  "Set the desktop mode, 0-default, 1-cloud.", NULL },
                { "help", 'h', 0, G_OPTION_ARG_NONE, &help, "Show help options", NULL },
                { NULL }
        };
        g_autoptr(GOptionContext) context = g_option_context_new (NULL);
        g_option_context_set_summary (context, "Set the desktop preferences.");
        g_option_context_add_main_entries (context, entries, NULL);

        if (!g_option_context_parse (context, &argc, &argv, NULL) || help || mode < 0) {
                g_autofree char *usage = g_option_context_get_help (context, TRUE, NULL);
                g_print ("%s", usage);
                return 0;
        }

        if (type == 1 || type == 2)
                g_warning ("Can't set the desktop mode to system, ignore it.");
        g_debug ("valid: %d, mode: %d", mode <= 1, mode);
        if (mode > 1) {
                g_warning ("Invalid mode: %d", mode);
                return 0;
        }
        g_autoptr(GSettings) settings = g_settings_new ("org.cdos");
        g_settings_set_int (settings, "desktop-mode", mode);
        g_settings_sync ();
        return 0;
}
