/** 
 * Copyright (c) 2016-2018 CPU and Fundamental Software Research Center, CAS
 *  
 * This software is published by the license of CPU-OS License，you can use and 
 * distibuted this software under this License. See CPU-OS Liense for more detail.
 *
 * You should have receive a copy of CPU-OS License. If not, please contact us 
 * by email <support_os@cpu-os.ac.cn>  
 * 
 **/
#include "applet-container.h"

struct _AppletContainerPrivate
{
    ClutterTimeline *timeline;
    ClutterAnimationMode mode;
    guint timeout_id;
};

G_DEFINE_TYPE_WITH_PRIVATE (AppletContainer, applet_container, ST_TYPE_WIDGET);

#define APPLET_CONTAINER_GET_PRIVATE(obj) \
    (G_TYPE_INSTANCE_GET_PRIVATE ((obj), APPLET_TYPE_CONTAINER, AppletContainerPrivate))

static void
applet_container_init (AppletContainer *self)
{
    self->priv = APPLET_CONTAINER_GET_PRIVATE (self);
}

static void
applet_container_dispose (GObject *gobj)
{

    G_OBJECT_CLASS (applet_container_parent_class)->dispose (gobj);
}

static void
applet_container_finalize (GObject *gobj)
{
    G_OBJECT_CLASS (applet_container_parent_class)->finalize (gobj);
}

static void
applet_container_get_preferred_width (ClutterActor *actor,
                                      gfloat  for_height,
                                      gfloat *min_width_p,
                                      gfloat *natural_width_p)
{
    StWidget *widget = ST_WIDGET (actor);
    StThemeNode *theme_node = st_widget_get_theme_node (widget);
    st_theme_node_adjust_for_height (theme_node, &for_height);

    gfloat min_w = 0, nat_w = 0;

    ClutterActorIter iter;
    ClutterActor *child = NULL;
    clutter_actor_iter_init (&iter, actor);
    while (clutter_actor_iter_next (&iter, &child))
    {
        gfloat child_min_w, child_nat_w;
        clutter_actor_get_preferred_width (child, for_height, &child_min_w, &child_nat_w);
        min_w = MAX (min_w, child_min_w);
        nat_w = MAX (nat_w, child_nat_w);
    }
    *min_width_p = min_w;
    *natural_width_p = nat_w;
    st_theme_node_adjust_preferred_width (theme_node, min_width_p, natural_width_p);
}

static void
applet_container_get_preferred_height (ClutterActor *actor,
                                       gfloat  for_width,
                                       gfloat *min_height_p,
                                       gfloat *natural_height_p)
{
    StWidget *widget = ST_WIDGET (actor);
    StThemeNode *theme_node = st_widget_get_theme_node (widget);
    st_theme_node_adjust_for_width (theme_node, &for_width);

    gfloat min_h = 0, nat_h = 0;

    ClutterActorIter iter;
    ClutterActor *child = NULL;
    clutter_actor_iter_init (&iter, actor);
    while (clutter_actor_iter_next (&iter, &child))
    {
        gfloat child_min_h, child_nat_h;
        clutter_actor_get_preferred_height (child, for_width, &child_min_h, &child_nat_h);
        min_h += child_min_h;
        nat_h += child_nat_h;
    }
    *min_height_p = min_h;
    *natural_height_p = nat_h;
    st_theme_node_adjust_preferred_height (theme_node, min_height_p, natural_height_p);
}

static void
applet_container_allocate (ClutterActor *actor,
                           const ClutterActorBox *box,
                           ClutterAllocationFlags flags)
{
 // clutter_box_layout_allocate ();
}

static void
applet_container_class_init (AppletContainerClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
    gobject_class->dispose = applet_container_dispose;
    gobject_class->finalize = applet_container_finalize;

    ClutterActorClass *actor_class = CLUTTER_ACTOR_CLASS (klass);
    actor_class->get_preferred_width = applet_container_get_preferred_width;
    actor_class->get_preferred_height = applet_container_get_preferred_height;
    actor_class->allocate = applet_container_allocate;
}
