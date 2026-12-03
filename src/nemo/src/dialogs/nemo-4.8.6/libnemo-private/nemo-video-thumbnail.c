/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "nemo-video-thumbnail.h"

#include <gio/gio.h>
#include <libffmpegthumbnailer/videothumbnailerc.h>

G_DEFINE_AUTOPTR_CLEANUP_FUNC (video_thumbnailer, video_thumbnailer_destroy)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (image_data, video_thumbnailer_destroy_image_data)

static image_data *
generate_frame (const char *path, int size)
{
    g_autoptr (video_thumbnailer) thumbnailer = video_thumbnailer_create ();
    g_autoptr (image_data) frame = video_thumbnailer_create_image_data ();

    if (thumbnailer == NULL || frame == NULL) {
        return NULL;
    }
    if (size > 0 && video_thumbnailer_set_size (thumbnailer, size, size) != 0) {
        return NULL;
    }
    if (video_thumbnailer_generate_thumbnail_to_buffer (thumbnailer, path, frame) != 0 ||
        frame->image_data_ptr == NULL || frame->image_data_size <= 0) {
        return NULL;
    }
    return g_steal_pointer (&frame);
}

void
generate_video_thumbnail (const char *path, const char *output, int size)
{
    g_return_if_fail (path != NULL && output != NULL);

    g_autoptr (image_data) frame = generate_frame (path, size);
    if (frame == NULL) {
        g_warning ("Failed to generate video thumbnail for %s", path);
        return;
    }

    g_autoptr (GError) error = NULL;
    if (!g_file_set_contents (output, (const char *) frame->image_data_ptr,
                             frame->image_data_size, &error)) {
        g_warning ("Failed to save video thumbnail: %s", error->message);
    }
}

GdkPixbuf *
generate_video_thumbnail_pixbuf (const char *uri, int size)
{
    g_return_val_if_fail (uri != NULL, NULL);
    g_autoptr (GFile) file = g_file_new_for_uri (uri);
    g_autofree char *path = g_file_get_path (file);
    if (path == NULL) {
        return NULL;
    }

    g_autoptr (image_data) frame = generate_frame (path, size);
    if (frame == NULL) {
        return NULL;
    }

    g_autoptr (GInputStream) stream = g_memory_input_stream_new_from_data (
        frame->image_data_ptr, frame->image_data_size, NULL);
    return gdk_pixbuf_new_from_stream (stream, NULL, NULL);
}
