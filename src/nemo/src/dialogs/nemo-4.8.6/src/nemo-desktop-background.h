/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NEMO_DESKTOP_BACKGROUND_H
#define NEMO_DESKTOP_BACKGROUND_H

#include <gtk/gtk.h>

typedef struct _NemoDesktopBackground NemoDesktopBackground;

gboolean nemo_window_check_composited_wm (GtkWindow *window);
NemoDesktopBackground *nemo_desktop_background_new (GtkWindow *window, gint monitor);
void nemo_desktop_background_free (NemoDesktopBackground *background);

#endif
