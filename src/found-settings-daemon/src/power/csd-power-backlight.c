/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "config.h"

#include <errno.h>
#include <math.h>
#include <gudev/gudev.h>
#include <glib/gi18n.h>
#include <string.h>

#include "csd-power-backlight.h"
#include "csd-power-manager.h"

#define SCREEN_BACKLIGHT_HELPER LIBEXECDIR "/csd-backlight-helper"

gchar **
get_helper_environ (void)
{
        static gsize environment;

        if (g_once_init_enter (&environment)) {
                gchar **values = g_get_environ ();
                values = g_environ_unsetenv (values, "SHELL");
                g_once_init_leave (&environment, (gsize) values);
        }

        return (gchar **) environment;
}

gint
gsd_power_backlight_abs_to_percentage (gint min, gint max, gint value)
{
        g_return_val_if_fail (max > min, -1);
        g_return_val_if_fail (value >= min, -1);
        g_return_val_if_fail (value <= max, -1);
        return round (100.0 * ((gdouble) value - min) / ((gdouble) max - min));
}

gint
gsd_power_backlight_percentage_to_abs (gint min, gint max, gint value)
{
        g_return_val_if_fail (max > min, -1);
        return round (min + ((gdouble) max - min) * value / 100.0);
}

static gint
read_backlight (const gchar *option, GError **error)
{
        gchar *argv[] = { SCREEN_BACKLIGHT_HELPER, (gchar *) option, NULL };
        g_autofree gchar *output = NULL;
        g_autofree gchar *diagnostic = NULL;
        gchar *end = NULL;
        gint status;

        if (!g_spawn_sync (NULL, argv, get_helper_environ (), G_SPAWN_SEARCH_PATH,
                           NULL, NULL, &output, &diagnostic, &status, error))
                return -1;
        if (status != 0) {
                g_set_error (error, CSD_POWER_MANAGER_ERROR, CSD_POWER_MANAGER_ERROR_FAILED,
                             "gsd-backlight-helper failed: %s", output ? output : "No reason");
                return -1;
        }

        errno = 0;
        gint64 value = g_ascii_strtoll (output, &end, 10);
        if (end == output || errno == ERANGE || value < 0 || value > G_MAXINT) {
                g_set_error (error, CSD_POWER_MANAGER_ERROR, CSD_POWER_MANAGER_ERROR_FAILED,
                             "Invalid backlight helper response: %s", output);
                return -1;
        }

        return value;
}

gint
backlight_get_abs (GError **error)
{
        return read_backlight ("--get-brightness", error);
}

gint
backlight_get_min (GError **error)
{
        backlight_get_max (error);
        return 0;
}

gint
backlight_get_max (GError **error)
{
        return read_backlight ("--get-max-brightness", error);
}

gint
backlight_get_percentage (GError **error)
{
        gint max = backlight_get_max (error);
        if (max < 0)
                return -1;

        gint value = backlight_get_abs (error);
        if (value < 0)
                return -1;

        return gsd_power_backlight_abs_to_percentage (0, max, value);
}

gboolean
backlight_set_abs (gint value, GError **error)
{
        g_autofree gchar *argument = g_strdup_printf ("%d", value);
        gchar *argv[] = { "pkexec", SCREEN_BACKLIGHT_HELPER, "--set-brightness", argument, NULL };
        gint status;

        if (!g_spawn_sync (NULL, argv, get_helper_environ (), G_SPAWN_SEARCH_PATH,
                           NULL, NULL, NULL, NULL, &status, error))
                return FALSE;
        return g_spawn_check_wait_status (status, error);
}

gboolean
backlight_set_percentage (gint *value, GError **error)
{
        gint max = backlight_get_max (error);
        if (max <= 0)
                return FALSE;

        *value = CLAMP (*value, 10, 100);
        gint absolute = gsd_power_backlight_percentage_to_abs (0, max, *value);
        if (!backlight_set_abs (absolute, error))
                return FALSE;

        *value = gsd_power_backlight_abs_to_percentage (0, max, absolute);
        return TRUE;
}

static gint
step_backlight (gboolean increase, GError **error)
{
        gint value = backlight_get_abs (error);
        if (value < 0)
                return -1;

        gint max = backlight_get_max (error);
        if (max <= 0)
                return -1;

        gint step = max > 18 ? (max + 1) / 20 : 1;
        if (increase)
                value = MIN (max, value + step);
        else
                value = MAX ((gint) round (0.1 * max), value - step);

        if (!backlight_set_abs (value, error))
                return -1;
        return gsd_power_backlight_abs_to_percentage (0, max, value);
}

gint
backlight_step_up (GError **error)
{
        return step_backlight (TRUE, error);
}

gint
backlight_step_down (GError **error)
{
        return step_backlight (FALSE, error);
}

gint
csd_backlight_helper_get_dmi_chassis_type (void)
{
        g_autoptr(GUdevClient) client = g_udev_client_new (NULL);
        GList *devices = g_udev_client_query_by_subsystem (client, "dmi");
        gint result = 0;

        for (GList *item = devices; item != NULL && result <= 0; item = item->next)
                result = g_udev_device_get_sysfs_attr_as_int (item->data, "chassis_type");

        g_list_free_full (devices, g_object_unref);
        return MAX (result, 0);
}

gboolean
csd_backlight_helper_get_dmi_product_name_type (void)
{
        g_autoptr(GUdevClient) client = g_udev_client_new (NULL);
        GList *devices = g_udev_client_query_by_subsystem (client, "dmi");
        gboolean result = FALSE;

        for (GList *item = devices; item != NULL && !result; item = item->next) {
                const gchar *product = g_udev_device_get_sysfs_attr (item->data, "product_name");
                result = product != NULL &&
                         (strstr (product, "AIO") != NULL || strstr (product, "All-in-One") != NULL);
        }

        g_list_free_full (devices, g_object_unref);
        return result;
}

gboolean
backlight_get_status (void)
{
        const gint chassis = csd_backlight_helper_get_dmi_chassis_type ();
        g_autofree gchar *vendor = NULL;

        g_file_get_contents ("/sys/class/dmi/id/sys_vendor", &vendor, NULL, NULL);
        if (vendor != NULL)
                g_strstrip (vendor);

        if (chassis == 23 && g_strcmp0 (vendor, "HIKVISION") == 0)
                return FALSE;
        if (chassis == 17 && g_strcmp0 (vendor, "PHYTIUM LTD") == 0)
                return TRUE;
        return (chassis >= 8 && chassis <= 11) || chassis == 14 || chassis == 30 ||
               (chassis == 23 && csd_backlight_helper_get_dmi_product_name_type ());
}

gboolean
csd_has_sys_backlight (void)
{
        g_autoptr(GUdevClient) client = g_udev_client_new (NULL);
        GList *devices = g_udev_client_query_by_subsystem (client, "backlight");
        gboolean supported = FALSE;

        for (GList *item = devices; item != NULL && !supported; item = item->next) {
                const gchar *type = g_udev_device_get_sysfs_attr (item->data, "type");
                supported = g_strcmp0 (type, "firmware") == 0 ||
                            g_strcmp0 (type, "platform") == 0 ||
                            g_strcmp0 (type, "raw") == 0;
        }
        g_list_free_full (devices, g_object_unref);
        return supported;
}

gchar *
get_kbd_backlight_dir_path (void)
{
        const gchar *root = "/sys/class/leds";
        g_autoptr(GDir) entries = g_dir_open (root, 0, NULL);
        const gchar *entry;

        if (entries == NULL)
                return NULL;

        while ((entry = g_dir_read_name (entries)) != NULL)
                if (strstr (entry, "kbd_backlight") != NULL)
                        return g_build_filename (root, entry, NULL);
        return NULL;
}

gboolean
cdos_util_spawn_command_line (const gchar *command)
{
        g_auto(GStrv) argv = NULL;
        g_autoptr(GError) error = NULL;

        if (!g_shell_parse_argv (command, NULL, &argv, &error) ||
            !g_spawn_async (NULL, argv, NULL,
                            G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                            NULL, NULL, NULL, &error)) {
                g_warning ("%s: %s", G_STRFUNC, error->message);
                return FALSE;
        }
        return TRUE;
}

void
notify_low_battery (const gchar *icon, const gchar *message)
{
        gchar *argv[] = { "notify-send", "-i", (gchar *) icon,
                            _("Low battery"), (gchar *) message, NULL };
        g_autoptr(GError) error = NULL;
        if (!g_spawn_async (NULL, argv, NULL, G_SPAWN_SEARCH_PATH,
                            NULL, NULL, NULL, &error))
                g_debug ("Unable to show low-battery notification: %s", error->message);
}
