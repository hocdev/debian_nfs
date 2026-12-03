// Created by zhangtao on 16-4-16.

#include "applet-window-button.h"
#include <math.h>
#include "applet-window-list.h"
#include "cdos-global.h"

G_DEFINE_TYPE (AppletWindowButton, applet_window_button, APPLET_TYPE_ICON_LABEL_BUTTON);


static void
applet_window_button_init (AppletWindowButton *self)
{
    // st_widget_add_style_class_name (ST_WIDGET (self), "window-list-window-button");
}

static void
applet_window_button_class_init (AppletWindowButtonClass *klass)
{
}

/* static void
applet_window_button_window_handle (AppletWindowButton *self)
{
    AppletWindowButtonPrivate *priv = self->priv;
    guint32 current_time = cdos_global_get_current_time (global);
    if (meta_window_has_focus (priv->meta_window))
    {
        meta_window_minimize (priv->meta_window);
    } else {
        gboolean minimized;
        g_object_get (priv->meta_window, "minimized", &minimized, NULL);
        if (minimized)
        {
            meta_window_unminimize (priv->meta_window);
        }
        meta_window_activate (priv->meta_window, current_time);
    }
} */

AppletWindowButton *
applet_window_button_new (CdosApp *app, gboolean is_favorite, MetaWindow *meta_window)
{
    AppletWindowButton *self;
    self = g_object_new (APPLET_TYPE_WINDOW_BUTTON,
                         "app", app,
                         "is-favorite", is_favorite,
                         "style-class", "window-list-window-button",
                         NULL);
    applet_icon_label_button_set_window (APPLET_ICON_LABEL_BUTTON (self), meta_window);
    return self;
}
