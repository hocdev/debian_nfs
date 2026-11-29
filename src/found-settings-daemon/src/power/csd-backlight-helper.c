/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <fcntl.h>
#include <gudev/gudev.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DMI_DIRECTORY "/sys/class/dmi/id"

enum {
    EXIT_INVALID_ARGUMENT = 3,
    EXIT_NO_DEVICE = 5,
    EXIT_UNSUPPORTED_DISPLAY = 6
};

typedef enum {
    BACKLIGHT_FIRMWARE,
    BACKLIGHT_PLATFORM,
    BACKLIGHT_RAW,
    BACKLIGHT_UNKNOWN
} BacklightType;

static BacklightType
backlight_type (GUdevDevice *device)
{
    const char *type = g_udev_device_get_sysfs_attr (device, "type");
    const char *types[] = { "firmware", "platform", "raw" };
    for (unsigned i = 0; i < G_N_ELEMENTS (types); i++)
        if (g_strcmp0 (type, types[i]) == 0)
            return i;
    return BACKLIGHT_UNKNOWN;
}

static gboolean
dmi_matches (const char *key, const char *expected)
{
    g_autofree char *path = g_build_filename (DMI_DIRECTORY, key, NULL);
    FILE *file = fopen (path, "r");
    char line[128];

    if (file == NULL) {
        g_print ("%s: %s %s\n", "csd_backlight_helper_compare_dmi_info", "Error opening file", path);
        return FALSE;
    }

    gboolean read_ok = fgets (line, sizeof line, file) != NULL;
    fclose (file);
    if (!read_ok) {
        g_print ("%s: %s %s\n", "csd_backlight_helper_compare_dmi_info", "Error reading file", path);
        return FALSE;
    }

    line[strcspn (line, "\n")] = '\0';
    return g_str_equal (line, expected);
}

static GUdevDevice *
named_backlight (GList *devices, const char *name, BacklightType *type)
{
    for (GList *item = devices; item != NULL; item = item->next) {
        GUdevDevice *device = item->data;
        if (g_strcmp0 (g_udev_device_get_name (device), name) != 0)
            continue;

        *type = backlight_type (device);
        if (*type != BACKLIGHT_UNKNOWN)
            return device;
        g_warning ("Failed to get backlight type of device %s. It's not one of 'firmware', 'platform', 'raw'.",
                   g_udev_device_get_sysfs_path (device));
    }
    return NULL;
}

static char *
find_backlight (BacklightType *type)
{
    static const struct {
        const char *family;
        const char *product;
        const char *version;
    } special_models[] = {
        { "Not Specified", "CP320Fh", "0.1" },
        { "ChaoRui", "ChaoRui Series", "V0.1" },
        { "Not Specified", "KaiTianN60f G2d", "V1.0" },
        { "TIANYI", "NULL", "NULL" }
    };

    g_autoptr(GUdevClient) client = g_udev_client_new (NULL);
    GList *devices = g_udev_client_query_by_subsystem (client, "backlight");
    if (devices == NULL)
        return NULL;

    GUdevDevice *chosen = NULL;
    for (unsigned i = 0; i < G_N_ELEMENTS (special_models) && chosen == NULL; i++) {
        if (dmi_matches ("product_family", special_models[i].family) &&
            dmi_matches ("product_name", special_models[i].product) &&
            dmi_matches ("product_version", special_models[i].version))
            chosen = named_backlight (devices, "jmgpu-backlight-1", type);
    }

    if (chosen == NULL)
        chosen = named_backlight (devices, "phytium", type);

    if (chosen == NULL) {
        *type = BACKLIGHT_UNKNOWN;
        for (GList *item = devices; item != NULL; item = item->next) {
            BacklightType candidate = backlight_type (item->data);
            if (candidate != BACKLIGHT_UNKNOWN && candidate <= *type) {
                chosen = item->data;
                *type = candidate;
            }
        }
    }

    char *path = chosen != NULL ? g_strdup (g_udev_device_get_sysfs_path (chosen)) : NULL;
    g_list_free_full (devices, g_object_unref);
    return path;
}

static gboolean
can_write_backlight (void)
{
    g_autoptr(GUdevClient) client = g_udev_client_new (NULL);
    GList *devices = g_udev_client_query_by_subsystem (client, "dmi");
    int chassis = 0;
    gboolean all_in_one = FALSE;
    for (GList *item = devices; item != NULL; item = item->next) {
        GUdevDevice *device = item->data;
        if (chassis == 0)
            chassis = g_udev_device_get_sysfs_attr_as_int (device, "chassis_type");

        const char *product = g_udev_device_get_sysfs_attr (device, "product_name");
        if (product != NULL && (strstr (product, "AIO") != NULL || strstr (product, "All-in-One") != NULL))
            all_in_one = TRUE;
    }
    g_list_free_full (devices, g_object_unref);

    g_autofree char *vendor = NULL;
    g_file_get_contents (DMI_DIRECTORY "/sys_vendor", &vendor, NULL, NULL);
    if (vendor != NULL)
        g_strstrip (vendor);
    if (chassis == 23 && g_strcmp0 (vendor, "HIKVISION") == 0)
        return FALSE;
    if (chassis == 17 && g_strcmp0 (vendor, "PHYTIUM LTD") == 0)
        return TRUE;
    return (chassis >= 8 && chassis <= 11) || chassis == 14 || chassis == 30 ||
           (chassis == 23 && all_in_one);
}

static int
read_brightness (const char *device, const char *attribute, GError **error)
{
    g_autofree char *path = g_build_filename (device, attribute, NULL);
    g_autofree char *text = NULL;
    if (!g_file_get_contents (path, &text, NULL, error))
        return -1;

    long value = strtol (text, NULL, 10);
    if (value >= 0 && value <= G_MAXINT)
        return (int) value;

    g_set_error (error, G_FILE_ERROR, G_FILE_ERROR_INVAL, "got invalid backlight value from %s", path);
    return -1;
}

static gboolean
write_brightness (const char *device, int value, GError **error)
{
    g_autofree char *path = g_build_filename (device, "brightness", NULL);
    int fd = open (path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        g_set_error (error, G_FILE_ERROR, G_FILE_ERROR_FAILED, "failed to open filename: %s", path);
        return FALSE;
    }

    g_autofree char *text = g_strdup_printf ("%i", value);
    size_t length = strlen (text);
    ssize_t written = write (fd, text, length);
    close (fd);
    if (written == (ssize_t) length)
        return TRUE;

    g_set_error (error, G_FILE_ERROR, G_FILE_ERROR_FAILED, "writing '%s' to %s failed", text, path);
    return FALSE;
}

int
main (int argc, char **argv)
{
    int target = -1;
    gboolean get = FALSE;
    gboolean get_maximum = FALSE;
    const GOptionEntry options[] = {
        { "set-brightness", 0, 0, G_OPTION_ARG_INT, &target, "Set the current brightness", NULL },
        { "get-brightness", 0, 0, G_OPTION_ARG_NONE, &get, "Get the current brightness", NULL },
        { "get-max-brightness", 0, 0, G_OPTION_ARG_NONE, &get_maximum, "Get the number of brightness levels supported", NULL },
        { NULL }
    };

    g_autoptr(GOptionContext) context = g_option_context_new (NULL);
    g_option_context_set_summary (context, "Cdos Settings Daemon Backlight Helper");
    g_option_context_add_main_entries (context, options, NULL);
    g_option_context_parse (context, &argc, &argv, NULL);
    if (target == -1 && !get && !get_maximum) {
        g_print ("No valid option was specified\n");
        return EXIT_INVALID_ARGUMENT;
    }

    BacklightType type;
    g_autofree char *device = find_backlight (&type);
    if (device == NULL) {
        g_print ("Could not get or set the value of the backlight: No backlight devices present\n");
        return EXIT_NO_DEVICE;
    }

    g_autoptr(GError) error = NULL;
    if (get || get_maximum) {
        int value = read_brightness (device, get ? "brightness" : "max_brightness", &error);
        if (value < 0) {
            g_print ("%s: %s\n", get ? "Could not get the value of the backlight" :
                      "Could not get the maximum value of the backlight", error->message);
            return EXIT_INVALID_ARGUMENT;
        }
        g_print ("%d", value);
        return 0;
    }

    if (getuid () != 0 || geteuid () != 0) {
        g_print ("This program can only be used by the root user\n");
        return EXIT_INVALID_ARGUMENT;
    }

    if (!can_write_backlight ()) {
        g_print ("The screen monitor does't support to change the backlight\n");
        return EXIT_UNSUPPORTED_DISPLAY;
    }

    int maximum = read_brightness (device, "max_brightness", &error);
    if (maximum < 0) {
        g_print ("Could not get the maximum value of the backlight: %s\n", error->message);
        return EXIT_INVALID_ARGUMENT;
    }

    if (type == BACKLIGHT_RAW)
        target = MAX (target, maximum >= 100 ? 1 : 0);
    if (!write_brightness (device, target, &error)) {
        g_print ("Could not set the value of the backlight: %s\n", error->message);
        return EXIT_INVALID_ARGUMENT;
    }
    return 0;
}
