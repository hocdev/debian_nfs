#ifndef VOS_INSTALLER_H
#define VOS_INSTALLER_H

#include <glib.h>
#include <gtk/gtk.h>

#define ASSETS_DIR "/usr/share/vos-installer/assets"
#define LIVE_MEDIUM "/run/live/medium"
#define SQUASHFS_RELATIVE_PATH "live/filesystem.squashfs"
#define SQUASHFS_PATH LIVE_MEDIUM "/" SQUASHFS_RELATIVE_PATH
#define LIVE_CHECKSUM_PATH LIVE_MEDIUM "/sha256sum.txt"
#define INSTALLER_RUN_DIR "/run/vos-installer"
#define TARGET_MOUNT INSTALLER_RUN_DIR "/target"

typedef struct {
    char *device;       /* e.g. /dev/sda or /dev/nvme0n1 */
    char *model;
    guint64 size_bytes;
} DiskInfo;

typedef struct {
    char *disk_device;
    char *full_name;
    char *username;
    char *password;
    char *hostname;
    char *timezone;
    gboolean create_swapfile;
} InstallConfig;

typedef void (*ProgressCallback)(double fraction, const char *status, const char *log_line, gpointer user_data);

GList *vos_installer_list_disks(void);
void vos_installer_free_disks(GList *disks);
gboolean vos_installer_is_uefi(void);
guint64 vos_installer_get_ram_mb(void);
const char *vos_installer_account_error(const char *username, const char *password, const char *hostname);
gboolean vos_installer_verify_image(const char *image_path, const char *manifest_path, GError **error);

gboolean vos_installer_run(const InstallConfig *cfg,
                           ProgressCallback cb,
                           gpointer cb_data,
                           char **error_out);

#endif /* VOS_INSTALLER_H */
