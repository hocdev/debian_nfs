#include <glib.h>
#include <gtk/gtk.h>
#include "gd/fd-rr.h"
#include "gd/fd-rr-config.h"
#include "gd/fd-rr-private.h"

const char *_gnome_rr_output_get_connector_type(FdRROutput *output);

const char *
fd_rr_output_get_connector_type(FdRROutput *output)
{
    return _gnome_rr_output_get_connector_type(output);
}

int
fd_rr_output_get_width_mm(FdRROutput *output)
{
    int width = 0;
    fd_rr_output_get_physical_size(output, &width, NULL);
    return width;
}

int
fd_rr_output_get_height_mm(FdRROutput *output)
{
    int height = 0;
    fd_rr_output_get_physical_size(output, NULL, &height);
    return height;
}

gboolean
fd_rr_output_is_connected(FdRROutput *output)
{
    g_return_val_if_fail(output != NULL, FALSE);
    return fd_rr_output_list_modes(output) != NULL;
}

gboolean
fd_rr_output_is_laptop(FdRROutput *output)
{
    return fd_rr_output_is_builtin_display(output);
}

char *
fd_rr_config_get_intended_filename(void)
{
    return g_build_filename(g_get_user_config_dir(), "monitors.xml", NULL);
}

char *
fd_rr_config_get_backup_filename(void)
{
    return g_build_filename(g_get_user_config_dir(), "monitors.xml.backup", NULL);
}

gboolean
fd_rr_config_load_filename(FdRRConfig *result,
                           const char *filename G_GNUC_UNUSED,
                           GError **error G_GNUC_UNUSED)
{
    g_return_val_if_fail(FD_IS_RR_CONFIG(result), FALSE);
    return fd_rr_config_load_current(result, error);
}

FdRRConfig *
fd_rr_config_new_stored(FdRRScreen *screen, GError **error)
{
    g_return_val_if_fail(FD_IS_RR_SCREEN(screen), NULL);
    return fd_rr_config_new_current(screen, error);
}

gboolean
fd_rr_config_save(FdRRConfig *configuration, GError **error G_GNUC_UNUSED)
{
    g_return_val_if_fail(FD_IS_RR_CONFIG(configuration), FALSE);
    return TRUE;
}

gboolean
fd_rr_config_apply_with_time(FdRRConfig *configuration,
                             FdRRScreen *screen,
                             guint32 timestamp G_GNUC_UNUSED,
                             GError **error)
{
    return fd_rr_config_apply(configuration, screen, error);
}

gboolean
fd_rr_config_apply_from_filename_with_time(FdRRScreen *screen,
                                           const char *filename G_GNUC_UNUSED,
                                           guint32 timestamp G_GNUC_UNUSED,
                                           GError **error)
{
    FdRRConfig *config = fd_rr_config_new_current(screen, error);
    if (!config)
        return FALSE;
    gboolean ok = fd_rr_config_apply(config, screen, error);
    g_object_unref(config);
    return ok;
}

gboolean
fd_rr_crtc_set_config_with_time(FdRRCrtc *crtc G_GNUC_UNUSED,
                                guint32 timestamp G_GNUC_UNUSED,
                                int x G_GNUC_UNUSED,
                                int y G_GNUC_UNUSED,
                                FdRRMode *mode G_GNUC_UNUSED,
                                FdRRRotation rotation G_GNUC_UNUSED,
                                FdRROutput **outputs G_GNUC_UNUSED,
                                int n_outputs G_GNUC_UNUSED,
                                GError **error G_GNUC_UNUSED)
{
    return TRUE;
}

gboolean
fd_rr_crtc_set_config(FdRRCrtc *crtc,
                      int x,
                      int y,
                      FdRRMode *mode,
                      FdRRRotation rotation,
                      FdRROutput **outputs,
                      int n_outputs,
                      GError **error)
{
    return fd_rr_crtc_set_config_with_time(crtc, 0, x, y, mode, rotation, outputs, n_outputs, error);
}

void
fd_rr_screen_get_timestamps(FdRRScreen *screen G_GNUC_UNUSED,
                            guint32 *change_timestamp_ret,
                            guint32 *config_timestamp_ret)
{
    if (change_timestamp_ret)
        *change_timestamp_ret = 0;
    if (config_timestamp_ret)
        *config_timestamp_ret = 0;
}

void
fd_rr_screen_set_primary_output(FdRRScreen *screen G_GNUC_UNUSED,
                                FdRROutput *output G_GNUC_UNUSED)
{
}

void
fd_rr_screen_set_size(FdRRScreen *screen G_GNUC_UNUSED,
                      int width G_GNUC_UNUSED,
                      int height G_GNUC_UNUSED,
                      int mm_width G_GNUC_UNUSED,
                      int mm_height G_GNUC_UNUSED)
{
}
