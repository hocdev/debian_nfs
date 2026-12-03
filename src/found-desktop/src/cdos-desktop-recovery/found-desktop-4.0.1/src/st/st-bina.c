/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
/*
 * st-bin.c: Basic container actor
 *
 * Copyright 2009 Intel Corporation.
 * Copyright 2009, 2010 Red Hat, Inc.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU Lesser General Public License,
 * version 2.1, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public License for
 * more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

/**
 * SECTION:st-bina
 * @short_description: 包含一个actor的简单container
 *
 * StBina是一个简单的container，其只有一个子对象ClutterActor。
 *
 * StBina继承自StWidget，因此这是完全可主题化的。
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <clutter/clutter.h>

#include "st-bina.h"
#include "st-enum-types.h"
#include "st-private.h"

#define ST_BINA_GET_PRIVATE(obj)       (st_bina_get_instance_private ((obj)))

struct _StBinaPrivate
{
  ClutterActor *child;

  StAlign       x_align;
  StAlign       y_align;

  guint         x_fill : 1;
  guint         y_fill : 1;
};

enum
{
  PROP_0,

  PROP_X_ALIGN,
  PROP_Y_ALIGN,
  PROP_X_FILL,
  PROP_Y_FILL
};

static void clutter_container_iface_init (ClutterContainerIface *iface);

G_DEFINE_TYPE_WITH_CODE (StBina, st_bina, ST_TYPE_WIDGET,
                         G_ADD_PRIVATE (StBina)
                         G_ADD_PRIVATE (StBina)
                         G_IMPLEMENT_INTERFACE (CLUTTER_TYPE_CONTAINER,
                                                clutter_container_iface_init));

static void
st_bina_add (ClutterContainer *container,
            ClutterActor     *actor)
{
  st_bina_set_child (ST_BINA (container), actor);
}

static void
st_bina_remove (ClutterContainer *container,
               ClutterActor     *actor)
{
  clutter_actor_remove_child ((ClutterActor*)container, actor);
}

static void
clutter_container_iface_init (ClutterContainerIface *iface)
{
  iface->add = st_bina_add;
  iface->remove = st_bina_remove;
}

static void
st_bina_allocate (ClutterActor          *self,
                 const ClutterActorBox *box,
                 ClutterAllocationFlags flags)
{
  StBinaPrivate *priv = ST_BINA (self)->priv;

  clutter_actor_set_allocation (self, box, flags);


  GList *allocating = priv->children;

  while (allocating) 
  {
    ClutterActor *child = allocating->data;
    if (child && clutter_actor_is_visible (child))
      {
        StThemeNode *theme_node = st_widget_get_theme_node (ST_WIDGET (self));
        ClutterActorBox childbox;
        gdouble x_align_f, y_align_f;

        st_theme_node_get_content_box (theme_node, box, &childbox);
        st_get_align_factors (priv->x_align, priv->y_align,
                              &x_align_f, &y_align_f);
        clutter_actor_allocate_align_fill (child, &childbox,
                                         x_align_f, y_align_f,
                                         priv->x_fill, priv->y_fill,
                                         flags);
    }

    allocating = allocating->next;
  }
}

static void
st_bina_get_preferred_width (ClutterActor *self,
                            gfloat        for_height,
                            gfloat       *min_width_p,
                            gfloat       *natural_width_p)
{
  StBinaPrivate *priv = ST_BINA (self)->priv;
  StThemeNode *theme_node = st_widget_get_theme_node (ST_WIDGET (self));

  st_theme_node_adjust_for_height (theme_node, &for_height);

  GList *children = priv->children;

  while (children) 
  {
    ClutterActor *child = children->data;
    if (child == NULL || !clutter_actor_is_visible (child))
      {
        if (min_width_p)
          *min_width_p = 0;

        if (natural_width_p)
          *natural_width_p = 0;
      }
    else
      {
        _st_actor_get_preferred_width (child, for_height, priv->y_fill,
                                       min_width_p,
                                       natural_width_p);
      }

    st_theme_node_adjust_preferred_width (theme_node, min_width_p, natural_width_p);
    children = children->next;
  }

}

static void
st_bina_get_preferred_height (ClutterActor *self,
                             gfloat        for_width,
                             gfloat       *min_height_p,
                             gfloat       *natural_height_p)
{
  StBinaPrivate *priv = ST_BINA (self)->priv;
  StThemeNode *theme_node = st_widget_get_theme_node (ST_WIDGET (self));

  st_theme_node_adjust_for_width (theme_node, &for_width);

  GList *children = priv->children;

  while (children) 
  {
    ClutterActor *child = children->data;
    if (child == NULL || !clutter_actor_is_visible (child))
      {
        if (min_height_p)
          *min_height_p = 0;

        if (natural_height_p)
          *natural_height_p = 0;
      }
    else
      {
        _st_actor_get_preferred_height (child, for_width, priv->x_fill,
                                        min_height_p,
                                        natural_height_p);
      }

    st_theme_node_adjust_preferred_height (theme_node, min_height_p, natural_height_p);
    children = children->next;
  }
}

static void
st_bina_dispose (GObject *gobject)
{
  StBinaPrivate *priv = ST_BINA (gobject)->priv;

  if (priv->children)
    g_list_foreach (priv->children, (GFunc)clutter_actor_destroy, NULL);

  G_OBJECT_CLASS (st_bina_parent_class)->dispose (gobject);
}

static void
st_bina_set_property (GObject      *gobject,
                     guint         prop_id,
                     const GValue *value,
                     GParamSpec   *pspec)
{
  StBina *bin = ST_BINA (gobject);

  switch (prop_id)
    {

    case PROP_X_ALIGN:
      st_bina_set_alignment (bin,
                            g_value_get_enum (value),
                            bin->priv->y_align);
      break;

    case PROP_Y_ALIGN:
      st_bina_set_alignment (bin,
                            bin->priv->x_align,
                            g_value_get_enum (value));
      break;

    case PROP_X_FILL:
      st_bina_set_fill (bin,
                       g_value_get_boolean (value),
                       bin->priv->y_fill);
      break;

    case PROP_Y_FILL:
      st_bina_set_fill (bin,
                       bin->priv->y_fill,
                       g_value_get_boolean (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (gobject, prop_id, pspec);
    }
}

static void
st_bina_get_property (GObject    *gobject,
                     guint       prop_id,
                     GValue     *value,
                     GParamSpec *pspec)
{
  StBinaPrivate *priv = ST_BINA (gobject)->priv;

  switch (prop_id)
    {

    case PROP_X_FILL:
      g_value_set_boolean (value, priv->x_fill);
      break;

    case PROP_Y_FILL:
      g_value_set_boolean (value, priv->y_fill);
      break;

    case PROP_X_ALIGN:
      g_value_set_enum (value, priv->x_align);
      break;

    case PROP_Y_ALIGN:
      g_value_set_enum (value, priv->y_align);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (gobject, prop_id, pspec);
    }
}

static void
st_bina_class_init (StBinaClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  ClutterActorClass *actor_class = CLUTTER_ACTOR_CLASS (klass);
  GParamSpec *pspec;

  //g_type_class_add_private (klass, sizeof (StBinaaPrivate));

  gobject_class->set_property = st_bina_set_property;
  gobject_class->get_property = st_bina_get_property;
  gobject_class->dispose = st_bina_dispose;

  actor_class->get_preferred_width = st_bina_get_preferred_width;
  actor_class->get_preferred_height = st_bina_get_preferred_height;
  actor_class->allocate = st_bina_allocate;

  /**
   * StBina:x-align:
   *
   * StBina子对象的水平对齐方式
   */
  pspec = g_param_spec_enum ("x-align",
                             "X Align",
                             "The horizontal alignment",
                             ST_TYPE_ALIGN,
                             ST_ALIGN_MIDDLE,
                             ST_PARAM_READWRITE);
  g_object_class_install_property (gobject_class, PROP_X_ALIGN, pspec);

  /**
   * StBina:y-align:
   *
   * StBina子对象的垂直对齐方式
   */
  pspec = g_param_spec_enum ("y-align",
                             "Y Align",
                             "The vertical alignment",
                             ST_TYPE_ALIGN,
                             ST_ALIGN_MIDDLE,
                             ST_PARAM_READWRITE);
  g_object_class_install_property (gobject_class, PROP_Y_ALIGN, pspec);

  /**
   * StBina:x-fill:
   *
   * 子对象是否应该填充水平区域
   */
  pspec = g_param_spec_boolean ("x-fill",
                                "X Fill",
                                "Whether the child should fill the "
                                "horizontal allocation",
                                FALSE,
                                ST_PARAM_READWRITE);
  g_object_class_install_property (gobject_class, PROP_X_FILL, pspec);

  /**
   * StBina:y-fill:
   *
   * 子对象是否应该填充垂直区域
   */
  pspec = g_param_spec_boolean ("y-fill",
                                "Y Fill",
                                "Whether the child should fill the "
                                "vertical allocation",
                                FALSE,
                                ST_PARAM_READWRITE);
  g_object_class_install_property (gobject_class, PROP_Y_FILL, pspec);
}

static void
st_bina_init (StBina *bin)
{
  bin->priv = ST_BINA_GET_PRIVATE (bin);

  bin->priv->x_align = ST_ALIGN_START;
  bin->priv->y_align = ST_ALIGN_START;
}

/**
 * st_bina_new:
 *
 * 新建StBina对象，只有一个子对象的container。
 *
 * Return value: 新建的StBina actor。
 */
StWidget *
st_bina_new (void)
{
  return g_object_new (ST_TYPE_BINA, NULL);
}

/**
 * st_bina_set_child:
 * @bin: StBina对象
 * @child: ClutterActor对象，或者NULL
 *
 * 设置child作为bin的子对象
 *
 * 如果bin有子对象，则先前的子对象buhui被移除。
 */
void
st_bina_set_child (StBina        *bin,
                   ClutterActor  *child)
{
  StBinaPrivate *priv;

  g_return_if_fail (ST_IS_BINA (bin));
  g_return_if_fail (child == NULL || CLUTTER_IS_ACTOR (child));

  priv = bin->priv;

  priv->children = g_list_prepend (priv->children, child);

  if (child)
    {
      clutter_actor_add_child (CLUTTER_ACTOR (bin), child);
    }

  clutter_actor_queue_relayout (CLUTTER_ACTOR (bin));
}

/**
 * st_bina_get_children:
 * @bin: StBina对象
 *
 * 返回bin子对象的指针
 *
 * Return value: ClutterActor对象，或者为NULL。
 */
GList *
st_bina_get_children (StBina *bin)
{
  g_return_val_if_fail (ST_IS_BINA (bin), NULL);

  return bin->priv->children;
}

/**
 * st_bina_set_alignment:
 * @bin: StBina对象
 * @x_align: 水平对齐
 * @y_align: 垂直对齐
 *
 * 设置StBina内子对象的水平和垂直对齐
 */
void
st_bina_set_alignment (StBina  *bin,
                      StAlign x_align,
                      StAlign y_align)
{
  StBinaPrivate *priv;
  gboolean changed = FALSE;

  g_return_if_fail (ST_IS_BINA (bin));

  priv = bin->priv;

  g_object_freeze_notify (G_OBJECT (bin));

  if (priv->x_align != x_align)
    {
      priv->x_align = x_align;
      g_object_notify (G_OBJECT (bin), "x-align");
      changed = TRUE;
    }

  if (priv->y_align != y_align)
    {
      priv->y_align = y_align;
      g_object_notify (G_OBJECT (bin), "y-align");
      changed = TRUE;
    }

  if (changed)
    clutter_actor_queue_relayout (CLUTTER_ACTOR (bin));

  g_object_thaw_notify (G_OBJECT (bin));
}

/**
 * st_bina_get_alignment:
 * @bin: StBina对象
 * @x_align: 返回水平对齐的地址，或者为NULL。
 * @y_align: 返回垂直对齐的地址，或者为NULL。
 *
 * 返回StBina内的子对象的水平和垂直对齐，有st_bina_set_alignment()设置。
 */
void
st_bina_get_alignment (StBina   *bin,
                      StAlign *x_align,
                      StAlign *y_align)
{
  StBinaPrivate *priv;

  g_return_if_fail (ST_IS_BINA (bin));

  priv = bin->priv;

  if (x_align)
    *x_align = priv->x_align;

  if (y_align)
    *y_align = priv->y_align;
}

/**
 * st_bina_set_fill:
 * @bin: StBina对象
 * @x_fill: 如果子对象水平填充bin对象，则返回TRUE。
 * @y_fill: 如果子对象垂直填充bin对象，则返回TRUE。
 *
 * 设置bin的子对象是否应该填充父对象的水平和垂直对齐
 */
void
st_bina_set_fill (StBina   *bin,
                 gboolean x_fill,
                 gboolean y_fill)
{
  StBinaPrivate *priv;
  gboolean changed = FALSE;

  g_return_if_fail (ST_IS_BINA (bin));

  priv = bin->priv;

  g_object_freeze_notify (G_OBJECT (bin));

  if (priv->x_fill != x_fill)
    {
      priv->x_fill = x_fill;
      changed = TRUE;

      g_object_notify (G_OBJECT (bin), "x-fill");
    }

  if (priv->y_fill != y_fill)
    {
      priv->y_fill = y_fill;
      changed = TRUE;

      g_object_notify (G_OBJECT (bin), "y-fill");
    }

  if (changed)
    clutter_actor_queue_relayout (CLUTTER_ACTOR (bin));

  g_object_thaw_notify (G_OBJECT (bin));
}

/**
 * st_bina_get_fill:
 * @bin: StBina对齐
 * @x_fill: 返回水平填充地址，或者为NULL。
 * @y_fill: 返回垂直填充地址，或者为NULL。
 *
 * 返回水平和垂直填充设置。
 */
void
st_bina_get_fill (StBina    *bin,
                 gboolean *x_fill,
                 gboolean *y_fill)
{
  g_return_if_fail (ST_IS_BINA (bin));

  if (x_fill)
    *x_fill = bin->priv->x_fill;

  if (y_fill)
    *y_fill = bin->priv->y_fill;
}
