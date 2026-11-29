/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <gtk/gtk.h>

void
gtk_style_context_get_background_color(GtkStyleContext *context,
                                       GtkStateFlags state, GdkRGBA *color)
{
    static gpointer original;

    if (g_once_init_enter(&original)) {
        gpointer function = dlsym(RTLD_NEXT, "gtk_style_context_get_background_color");
        g_assert(function != NULL);
        g_once_init_leave(&original, function);
    }

    void (*get_color)(GtkStyleContext *, GtkStateFlags, GdkRGBA *) = original;
    get_color(context, state, color);

    /* Nemo multiplies the desktop icon's RGB by the hovered item's background.
     * Keep the icon visible when the theme supplies black for that background. */
    if (state == GTK_STATE_FLAG_PRELIGHT &&
        color->red == 0.0 && color->green == 0.0 && color->blue == 0.0 &&
        gtk_style_context_has_class(context, "nemo-desktop") &&
        gtk_style_context_has_class(context, "nemo-canvas-item")) {
        color->red = color->green = color->blue = 1.0;
    }
}
