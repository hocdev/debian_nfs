/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib.h>
#include <glib/gstdio.h>
#include <unistd.h>

int
main (int argc, char **argv)
{
        if (argc < 2) {
                g_log ("apt-tools-remove", G_LOG_LEVEL_WARNING, "argc must > 1");
                return 0;
        }

        const char *name = argv[1];
        if (strchr (name, '/') != NULL || !g_str_has_suffix (name, ".desktop"))
                return 0;

        g_autofree char *path = g_build_filename ("/usr/share/applications", name, NULL);
        if (!g_file_test (path, G_FILE_TEST_EXISTS))
                return 0;

        g_log ("apt-tools-remove", G_LOG_LEVEL_MESSAGE, "rm a desktop file: %s", path);
        if (g_unlink (path) != 0)
                return 0;
        sleep (1);
        return 0;
}
