/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib.h>
#include <string.h>
#include <upower.h>

#define CPUFREQ_CONFIG "/etc/desktop/cpufreq-settings"
#define BOARD_NAME "/sys/class/dmi/id/board_name"

static int
last_cpu_index (void)
{
    char *args[] = { "cpufreq-info", NULL };
    g_autofree char *output = NULL;
    if (!g_spawn_sync (NULL, args, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                       NULL, NULL, &output, NULL, NULL, NULL))
        return 0;

    const char prefix[] = "analyzing CPU ";
    const char *cursor = output;
    int last = 0;
    while ((cursor = g_strstr_len (cursor, -1, prefix)) != NULL) {
        cursor += sizeof prefix - 1;
        char *end;
        gint64 index = g_ascii_strtoll (cursor, &end, 10);
        if (end != cursor && *end == ':' && index >= -1 && index < G_MAXINT)
            last = (int) index;
        cursor = end;
    }
    return last;
}

static char *
governor_arguments (const char *governor, gboolean battery)
{
    const char *governors[] = { "ondemand", "performance", "powersave" };
    unsigned profile;
    for (profile = 0; profile < G_N_ELEMENTS (governors); profile++) {
        if (g_str_equal (governor, governors[profile]))
            break;
    }
    if (profile == G_N_ELEMENTS (governors))
        return NULL;

    g_autoptr(GKeyFile) config = g_key_file_new ();
    g_autoptr(GError) error = NULL;
    if (!g_key_file_load_from_file (config, CPUFREQ_CONFIG, G_KEY_FILE_NONE, &error)) {
        g_warning ("Could not load GKeyfile: %s", error->message);
        return g_strdup_printf ("-g %s", governor);
    }

    g_autofree char *board = NULL;
    if (!g_file_get_contents (BOARD_NAME, &board, NULL, NULL))
        return g_strdup_printf ("-g %s", governor);

    char *newline = strchr (board, '\n');
    if (newline != NULL)
        *newline = '\0';
    gsize mode_count = 0;
    gsize limit_count = 0;
    g_auto(GStrv) modes = g_key_file_get_string_list (
        config, board, battery ? "FreqModeOnBattery" : "FreqModeOnPower", &mode_count, NULL);
    g_autofree int *limits = g_key_file_get_integer_list (
        config, board, battery ? "FreqLimitOnBattery" : "FreqLimitOnPower", &limit_count, NULL);

    if (mode_count == G_N_ELEMENTS (governors) && limit_count == 2 * mode_count)
        return g_strdup_printf ("-g %s -d %d -u %d", modes[profile],
                                limits[2 * profile], limits[2 * profile + 1]);
    return g_strdup_printf ("-g %s", governor);
}

int
main (int argc, char **argv)
{
    if (argc != 2) {
        g_warning ("Please input right parameters");
        return 0;
    }

    int last = last_cpu_index ();
    g_autoptr(UpClient) client = up_client_new ();
    gboolean battery = client != NULL && up_client_get_on_battery (client);
    g_autofree char *arguments = governor_arguments (argv[1], battery);
    if (arguments == NULL)
        return 0;

    for (int cpu = 0; cpu <= last; cpu++) {
        g_autofree char *command = g_strdup_printf ("cpufreq-set -c %d %s", cpu, arguments);
        g_autoptr(GError) error = NULL;
        if (!g_spawn_command_line_async (command, &error))
            g_warning ("%s", error->message);
        g_message ("%s", command);
    }
    return 0;
}
