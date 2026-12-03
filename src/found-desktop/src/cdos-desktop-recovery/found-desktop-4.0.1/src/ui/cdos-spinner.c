/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "cdos-spinner.h"

#include <gdk-pixbuf/gdk-pixbuf.h>

struct _CdosSpinner
{
    StWidget parent;
    guint interval_ms;
    gchar *filename;
    ClutterActor *box;
    ClutterActor *image;
    GdkPixbufAnimation *animation;
    GdkPixbufAnimationIter *iterator;
    guint timeout;
};

G_DEFINE_TYPE (CdosSpinner, cdos_spinner, ST_TYPE_WIDGET)

static void
cdos_spinner_clear_animation (CdosSpinner *self)
{
    g_clear_handle_id (&self->timeout, g_source_remove);
    g_clear_object (&self->iterator);
}

static gboolean
cdos_spinner_draw_next_frame (gpointer data)
{
    CdosSpinner *self = data;
    if (!self->iterator)
        self->iterator = gdk_pixbuf_animation_get_iter (self->animation, NULL);
    else if (!gdk_pixbuf_animation_iter_advance (self->iterator, NULL))
        return G_SOURCE_CONTINUE;

    GdkPixbuf *pixbuf = gdk_pixbuf_animation_iter_get_pixbuf (self->iterator);
    if (!pixbuf)
    {
        self->timeout = 0;
        return G_SOURCE_REMOVE;
    }


    g_autoptr(ClutterImage) image = CLUTTER_IMAGE (clutter_image_new ());
    g_autoptr(GBytes) pixels = gdk_pixbuf_read_pixel_bytes (pixbuf);
    CoglPixelFormat format = gdk_pixbuf_get_has_alpha (pixbuf) ?
        COGL_PIXEL_FORMAT_RGBA_8888 : COGL_PIXEL_FORMAT_RGB_888;

    if (clutter_image_set_bytes (image, pixels, format,
                                 gdk_pixbuf_get_width (pixbuf),
                                 gdk_pixbuf_get_height (pixbuf),
                                 gdk_pixbuf_get_rowstride (pixbuf), NULL))
        clutter_actor_set_content (self->image, CLUTTER_CONTENT (image));

    return G_SOURCE_CONTINUE;
}

void
cdos_spinner_set_frame_rate (CdosSpinner *self, guint interval_ms)
{
    if (interval_ms != 0)
        self->interval_ms = interval_ms;
}

void
cdos_spinner_start (CdosSpinner *self)
{
    clutter_actor_show (CLUTTER_ACTOR (self));
    if (!self->timeout && self->animation && cdos_spinner_draw_next_frame (self))
        self->timeout = g_timeout_add (self->interval_ms, cdos_spinner_draw_next_frame, self);
}

void
cdos_spinner_stop (CdosSpinner *self)
{
    clutter_actor_hide (CLUTTER_ACTOR (self));
    cdos_spinner_clear_animation (self);
}

static void
cdos_spinner_dispose (GObject *object)
{
    CdosSpinner *self = CDOS_SPINNER (object);
    cdos_spinner_clear_animation (self);
    g_clear_object (&self->animation);
    G_OBJECT_CLASS (cdos_spinner_parent_class)->dispose (object);
}

static void
cdos_spinner_finalize (GObject *object)
{
    CdosSpinner *self = CDOS_SPINNER (object);
    g_clear_pointer (&self->filename, g_free);
    G_OBJECT_CLASS (cdos_spinner_parent_class)->finalize (object);
}

static void
cdos_spinner_class_init (CdosSpinnerClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS (klass);
    object_class->dispose = cdos_spinner_dispose;
    object_class->finalize = cdos_spinner_finalize;
}

static void
cdos_spinner_init (CdosSpinner *self)
{
    self->interval_ms = 100;
}

CdosSpinner *
cdos_spinner_new (const gchar *filename)
{
    CdosSpinner *self = g_object_new (CDOS_TYPE_SPINNER, NULL);
    self->filename = g_strdup (filename ? filename : CDOS_DATADIR "/data/spinner.gif");
    self->box = g_object_new (ST_TYPE_BOX_LAYOUT, "x-expand", TRUE, "vertical", TRUE, NULL);
    self->image = clutter_actor_new ();
    clutter_actor_add_child (self->box, self->image);
    clutter_actor_add_child (CLUTTER_ACTOR (self), self->box);
    clutter_actor_hide (CLUTTER_ACTOR (self));

    self->animation = gdk_pixbuf_animation_new_from_file (self->filename, NULL);
    if (self->animation)
        clutter_actor_set_size (self->image,
                                gdk_pixbuf_animation_get_width (self->animation),
                                gdk_pixbuf_animation_get_height (self->animation));
    else
        g_warning ("Can't find the spinner file: %s", self->filename);

    return self;
}
