// Created by zhangtao on 16-4-16.

#ifndef __APPLET_APP_TRACKER_H__
#define __APPLET_APP_TRACKER_H__
#include <glib-object.h>
#include <meta/window.h>
#include "applet-window-list-private.h"
#include "cdos-window-tracker.h"
#include "cdos-app.h"

#define APPLET_TYPE_APP_TRACKER (applet_app_tracker_get_type ())
#define APPLET_APP_TRACKER(obj) (G_TYPE_CHECK_INSTANCE_CAST ((obj), APPLET_TYPE_APP_TRACKER, AppletAppTracker))
#define APPLET_IS_APP_TRACKER(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), APPLET_TYPE_APP_TRACKER))
#define APPLET_APP_TRACKER_CLASS(klass)                                                                                \
    (G_TYPE_CHECK_CLASS_CAST ((klass), APPLET_TYPE_APP_TRACKER, AppletAppTrackerClass))
#define APPLET_IS_APP_TRACKER_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE ((obj), APPLET_TYPE_APP_TRACKER))
#define APPLET_APP_TRACKER_GET_CLASS(obj)                                                                              \
    (G_TYPE_INSTANCE_GET_CLASS ((obj), APPLET_TYPE_APP_TRACKER, AppletAppTrackerClass))

typedef struct _AppletAppTrackerClass AppletAppTrackerClass;
typedef struct _AppletAppTrackerPrivate AppletAppTrackerPrivate;

struct _AppletAppTracker
{
    GObject parent;
    /*private*/
    AppletAppTrackerPrivate *priv;
};

struct _AppletAppTrackerClass
{
    GObjectClass parent_class;
};

GType applet_app_tracker_get_type (void);
AppletAppTracker *applet_app_tracker_new (void);

CdosApp *applet_app_tracker_get_window_app (AppletAppTracker *self, MetaWindow *meta_window);

void applet_app_tracker_remove_window (AppletAppTracker *self, MetaWindow *meta_window);



#endif //__APPLET_APP_TRACKER_H__
