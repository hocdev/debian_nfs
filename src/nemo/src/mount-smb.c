/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <gio/gio.h>

typedef struct {
        GMainLoop *loop;
        gsize pending;
} Mounts;

static void
mount_finished (GObject *source, GAsyncResult *result, gpointer data)
{
        Mounts *mounts = data;
        GFile *file = G_FILE (source);
        g_autoptr(GError) error = NULL;
        if (!g_file_mount_enclosing_volume_finish (file, result, &error)) {
                g_autofree char *uri = g_file_get_uri (file);
                if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_ALREADY_MOUNTED))
                        g_print ("%s already mounted\n", uri);
                else
                        g_print ("Mount saved smb \"%s\" failed\n", uri);
        }
        if (--mounts->pending == 0)
                g_main_loop_quit (mounts->loop);
}

int
main (void)
{
        g_autofree char *path = g_build_filename (g_get_user_data_dir (), "smb-automounts", NULL);
        g_autoptr(GKeyFile) config = g_key_file_new ();
        g_autoptr(GError) error = NULL;
        if (!g_key_file_load_from_file (config, path, G_KEY_FILE_NONE, &error)) {
                if (!g_error_matches (error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
                        g_print ("Unable to open the smb keyfile: %s\n", error->message);
                return 0;
        }

        gsize length = 0;
        g_auto(GStrv) uris = g_key_file_get_string_list (config, "smb-uris", "uris", &length, NULL);
        if (length == 0)
                return 0;

        g_autoptr(GMainLoop) loop = g_main_loop_new (NULL, FALSE);
        g_autoptr(GMountOperation) operation = g_mount_operation_new ();
        Mounts mounts = { loop, length };
        for (gsize i = 0; i < length; i++) {
                g_autoptr(GFile) file = g_file_new_for_uri (uris[i]);
                g_file_mount_enclosing_volume (file, G_MOUNT_MOUNT_NONE, operation, NULL,
                                               mount_finished, &mounts);
        }
        g_main_loop_run (loop);
        return 0;
}
