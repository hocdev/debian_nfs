/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib.h>
#include <string.h>

extern int fd_dmi_get_chassis_type (void);

static gboolean
performance_chassis (void)
{
    int type = fd_dmi_get_chassis_type ();
    return type == 1 || type == 2 || type == 3 || type == 8 || type == 11;
}

static gboolean
use_default_aspm (void)
{
    char *args[] = { "lscpu", NULL };
    g_auto(GStrv) environment = g_get_environ ();
    environment = g_environ_setenv (environment, "LC_ALL", "C", TRUE);
    g_autofree char *output = NULL;
    if (!g_spawn_sync (NULL, args, environment, G_SPAWN_SEARCH_PATH, NULL, NULL,
                       &output, NULL, NULL, NULL))
        return FALSE;

    const char *field = g_strrstr (output, "Vendor ID:");
    if (field == NULL)
        return FALSE;

    field += strlen ("Vendor ID:");
    g_autofree char *vendor = g_strndup (field, strcspn (field, "\n"));
    g_strstrip (vendor);
    return g_str_equal (vendor, "CentaurHauls") || g_str_equal (vendor, "Shanghai");
}

static void
set_nvme_power_saving (gboolean enabled)
{
    char *list_command[] = { "fdisk", "-l", NULL };
    g_autofree char *disk_list = NULL;
    g_autoptr(GError) error = NULL;
    if (!g_spawn_sync (NULL, list_command, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
                       &disk_list, NULL, NULL, &error)) {
        g_debug ("failed to list disks: %s", error->message);
        return;
    }

    g_auto(GStrv) lines = g_strsplit (disk_list, "\n", -1);
    for (char **line = lines; *line != NULL; line++) {
        if (!g_str_has_prefix (*line, "/dev/"))
            continue;

        g_autofree char *path = g_strndup (*line, strcspn (*line, " \t\r"));
        char *args[] = {
            "nvme", "set-feature", "-f", "0x0c", "-v", enabled ? "1" : "0", path, NULL
        };
        int status;
        g_autofree char *output = NULL;
        g_autoptr(GError) command_error = NULL;
        if (!g_spawn_sync (NULL, args, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, &output,
                           NULL, &status, &command_error)) {
            g_debug ("failed to set nvme aspt: %s", command_error->message);
            continue;
        }
        g_debug ("set_nvme_aspt stdout_data: %s  exit_status: %d", output, status);
    }
}

int
main (int argc, char **argv)
{
    if (argc != 2) {
        g_warning ("Please input right parameter");
        return -1;
    }

    gboolean saving = g_str_equal (argv[1], "savepower");
    if (!saving && !g_str_equal (argv[1], "other")) {
        g_warning ("Please input right paramenter");
        return -1;
    }

    const char *policy = "performance";
    if (saving) {
        if (use_default_aspm ())
            policy = "default";
        else if (!performance_chassis ())
            policy = "powersave";
    }

    set_nvme_power_saving (saving);

    g_autofree char *command = g_strdup_printf (
        "sh -c \"echo %s > /sys/module/pcie_aspm/parameters/policy\"", policy);
    g_autoptr(GError) error = NULL;
    if (!g_spawn_command_line_async (command, &error))
        g_debug ("failed to set pcie aspm: %s", error->message);
    return 0;
}
