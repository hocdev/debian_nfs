/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "nemo-desktop-background.h"

#define GNOME_DESKTOP_USE_UNSTABLE_API
#include <libgnome-desktop/gnome-bg.h>

struct _NemoDesktopBackground {
    GtkWidget *window;
    GdkScreen *screen;
    GSettings *settings;
    GnomeBG *renderer;
    cairo_surface_t *surface;
    int width;
    int height;
    int scale;
    gulong draw_id;
    gulong composited_id;
};

gboolean
nemo_window_check_composited_wm (GtkWindow *window)
{
    g_return_val_if_fail (GTK_IS_WINDOW (window), TRUE);

    GdkScreen *screen = gtk_window_get_screen (window);
    return screen != NULL && gdk_screen_is_composited (screen);
}

static void
invalidate_surface (GObject *object, NemoDesktopBackground *background)
{
    (void) object;
    g_clear_pointer (&background->surface, cairo_surface_destroy);
    if (background->window != NULL) {
        gtk_widget_queue_draw (background->window);
    }
}

static void
background_settings_changed (GSettings *settings, const char *key, NemoDesktopBackground *background)
{
    (void) key;
    gnome_bg_load_from_preferences (background->renderer, settings);
    invalidate_surface (G_OBJECT (settings), background);
}

static GdkRectangle
get_background_area (NemoDesktopBackground *background, GdkWindow *window, int *x, int *y)
{
    GdkRectangle area = { 0, 0, gdk_window_get_width (window), gdk_window_get_height (window) };

    *x = 0;
    *y = 0;
    if (gnome_bg_get_placement (background->renderer) != G_DESKTOP_BACKGROUND_STYLE_SPANNED) {
        return area;
    }

    GdkDisplay *display = gdk_window_get_display (window);
    int monitors = gdk_display_get_n_monitors (display);
    for (int i = 0; i < monitors; i++) {
        GdkRectangle geometry;
        gdk_monitor_get_geometry (gdk_display_get_monitor (display, i), &geometry);

        if (i == 0) {
            area = geometry;
        } else {
            gdk_rectangle_union (&area, &geometry, &area);
        }
    }

    if (monitors > 0) {
        gdk_window_get_origin (window, x, y);
        *x = area.x - *x;
        *y = area.y - *y;
    }
    return area;
}

static gboolean
draw_background (GtkWidget *widget, cairo_t *cr, NemoDesktopBackground *background)
{
    if (nemo_window_check_composited_wm (GTK_WINDOW (widget))) {
        return FALSE;
    }

    GdkWindow *window = gtk_widget_get_window (widget);
    if (window == NULL || !gtk_cairo_should_draw_window (cr, window)) {
        return FALSE;
    }

    int x, y;
    int scale = gdk_window_get_scale_factor (window);
    GdkRectangle area = get_background_area (background, window, &x, &y);
    if (area.width < 1 || area.height < 1) {
        return FALSE;
    }

    if (background->surface == NULL || background->width != area.width ||
        background->height != area.height || background->scale != scale) {
        g_clear_pointer (&background->surface, cairo_surface_destroy);
        background->surface = gnome_bg_create_surface (background->renderer, window,
                                                       area.width, area.height);
        background->width = area.width;
        background->height = area.height;
        background->scale = scale;
    }

    if (background->surface != NULL &&
        cairo_surface_status (background->surface) == CAIRO_STATUS_SUCCESS) {
        cairo_save (cr);
        cairo_set_source_surface (cr, background->surface, x, y);
        /* GnomeBG can return a 1×1 surface for a solid color. */
        cairo_pattern_set_extend (cairo_get_source (cr), CAIRO_EXTEND_REPEAT);
        cairo_paint (cr);
        cairo_restore (cr);
    }
    return FALSE;
}

NemoDesktopBackground *
nemo_desktop_background_new (GtkWindow *window, gint monitor)
{
    (void) monitor;
    g_return_val_if_fail (GTK_IS_WINDOW (window), NULL);

    NemoDesktopBackground *background = g_new0 (NemoDesktopBackground, 1);
    background->window = GTK_WIDGET (window);
    g_object_add_weak_pointer (G_OBJECT (window), (gpointer *) &background->window);
    background->screen = g_object_ref (gtk_window_get_screen (window));
    background->settings = g_settings_new ("org.cdos.desktop.background");
    background->renderer = gnome_bg_new ();
    gnome_bg_load_from_preferences (background->renderer, background->settings);

    g_signal_connect (background->settings, "changed", G_CALLBACK (background_settings_changed), background);
    g_signal_connect (background->renderer, "changed", G_CALLBACK (invalidate_surface), background);
    g_signal_connect (background->renderer, "transitioned", G_CALLBACK (invalidate_surface), background);
    background->composited_id = g_signal_connect (background->screen, "composited-changed",
                                                  G_CALLBACK (invalidate_surface), background);
    background->draw_id = g_signal_connect (window, "draw", G_CALLBACK (draw_background), background);
    return background;
}

void
nemo_desktop_background_free (NemoDesktopBackground *background)
{
    if (background == NULL) {
        return;
    }

    if (background->window != NULL) {
        g_signal_handler_disconnect (background->window, background->draw_id);
        g_object_remove_weak_pointer (G_OBJECT (background->window), (gpointer *) &background->window);
    }
    g_signal_handler_disconnect (background->screen, background->composited_id);
    g_clear_object (&background->screen);
    g_clear_object (&background->settings);
    g_clear_object (&background->renderer);
    g_clear_pointer (&background->surface, cairo_surface_destroy);
    g_free (background);
}
