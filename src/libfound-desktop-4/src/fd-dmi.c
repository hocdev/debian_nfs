#include <stdio.h>
#include <stdlib.h>
#include <glib.h>
#include <gudev/gudev.h>

static gint
map_chassis_type(gint chassis)
{
    switch (chassis) {
        case 3:  return 1;
        case 6:  return 2;
        case 7:  return 3;
        case 8:  return 4;
        case 9:  return 5;
        case 10: return 6;
        case 11: return 7;
        case 13: return 8;
        case 14: return 9;
        case 17: return 10;
        case 23: return 11;
        case 28: return 12;
        case 29: return 13;
        case 30: return 14;
        case 34: return 15;
        case 35: return 16;
        default: return 0;
    }
}

gint
fd_dmi_get_chassis_type(void)
{
    GUdevClient *client = g_udev_client_new(NULL);
    GList *devices = g_udev_client_query_by_subsystem(client, "dmi");
    gint chassis = 0;

    for (GList *l = devices; l != NULL; l = l->next) {
        GUdevDevice *dev = G_UDEV_DEVICE(l->data);
        gint val = g_udev_device_get_sysfs_attr_as_int(dev, "chassis_type");
        if (val > 0) {
            chassis = val;
            break;
        }
    }

    g_object_unref(client);
    g_list_free_full(devices, g_object_unref);

    if (chassis <= 0 && g_file_test("/etc/desktop/dmi", G_FILE_TEST_EXISTS)) {
        FILE *fp = fopen("/etc/desktop/dmi", "r");
        if (fp) {
            char buf[64] = {0};
            if (fread(buf, 1, sizeof(buf) - 1, fp) > 0) {
                chassis = (gint)strtol(buf, NULL, 10);
            }
            fclose(fp);
        }
    }

    g_log("FoundDesktop", G_LOG_LEVEL_DEBUG, "%s, chassis_type = %d",
          "fd_dmi_get_chassis_type", chassis);
    return map_chassis_type(chassis);
}
