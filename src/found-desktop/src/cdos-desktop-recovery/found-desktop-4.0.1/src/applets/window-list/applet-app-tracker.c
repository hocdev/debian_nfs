// Created by zhangtao on 16-4-16.

#include "applet-app-tracker.h"

struct _AppletAppTrackerPrivate
{
    CdosWindowTracker *window_tracker;
    GTree *tree;
};

G_DEFINE_TYPE_WITH_PRIVATE (AppletAppTracker, applet_app_tracker, G_TYPE_OBJECT);

static void applet_app_tracker_dispose (GObject *object);
static void applet_app_tracker_finalize (GObject *object);

static gint
key_compare_func (gconstpointer a, gconstpointer b)
{
    return (gint)((intptr_t)a - (intptr_t)b);
}

static void
applet_app_tracker_init (AppletAppTracker *self)
{
    AppletAppTrackerPrivate *priv;
    self->priv = applet_app_tracker_get_instance_private (self);
    priv = self->priv;
    priv->tree = g_tree_new (key_compare_func);

    priv->window_tracker = cdos_window_tracker_get_default ();
    g_object_ref (priv->window_tracker);
}

static void
applet_app_tracker_class_init (AppletAppTrackerClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS (klass);

    gobject_class->dispose = applet_app_tracker_dispose;
    gobject_class->finalize = applet_app_tracker_finalize;
}

static void
applet_app_tracker_dispose (GObject *object)
{
    AppletAppTracker *self = APPLET_APP_TRACKER (object);
    AppletAppTrackerPrivate *priv = self->priv;
    if (priv->window_tracker)
    {
        g_object_unref (priv->window_tracker);
        priv->window_tracker = NULL;
    }
    g_clear_pointer (&priv->tree, g_tree_destroy);

    G_OBJECT_CLASS (applet_app_tracker_parent_class)->dispose (object);
}

static void
applet_app_tracker_finalize (GObject *object)
{
    // AppletAppTracker *self = APPLET_APP_TRACKER (object);

    G_OBJECT_CLASS (applet_app_tracker_parent_class)->finalize (object);
}

AppletAppTracker *
applet_app_tracker_new (void)
{
    AppletAppTracker *self;
    self = g_object_new (APPLET_TYPE_APP_TRACKER, NULL);
    return self;
}

CdosApp *
applet_app_tracker_get_window_app (AppletAppTracker *self, MetaWindow *meta_window)
{
    CdosApp *app = NULL;

    AppletAppTrackerPrivate *priv = self->priv;
    MetaWindowType meta_window_type = meta_window_get_window_type (meta_window);
    if (meta_window_type == META_WINDOW_NORMAL)
    {
        app = cdos_window_tracker_get_window_app (priv->window_tracker, meta_window);
        if (app == NULL)
        {
            app = g_tree_lookup (priv->tree, meta_window);
        }
        else
        {
            g_tree_insert (priv->tree, meta_window, app);
        }
    }

    return app;
}

void
applet_app_tracker_remove_window (AppletAppTracker *self, MetaWindow *meta_window)
{
    g_tree_remove (self->priv->tree, meta_window);
}
