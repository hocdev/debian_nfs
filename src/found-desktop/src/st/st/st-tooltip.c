/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <math.h>

#include "st-tooltip.h"
#include "st-label.h"

struct _StTooltip
{
  StWidget parent;
};

typedef struct
{
  StLabel *label;
  ClutterActor *source;
} StTooltipPrivate;

typedef struct
{
  StTooltipConstrainFunc constrain;
  gpointer data;
  GDestroyNotify destroy;
} TooltipConstraint;

enum
{
  PROP_0,
  PROP_LABEL,
  PROP_SOURCE,
  N_PROPS
};

static GParamSpec *properties[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (StTooltip, st_tooltip, ST_TYPE_WIDGET)

static GQuark
constraint_quark (void)
{
  return g_quark_from_static_string ("st-tooltip-constrain-func");
}

static void
tooltip_constraint_free (gpointer data)
{
  TooltipConstraint *constraint = data;
  if (constraint->destroy)
    constraint->destroy (constraint->data);
  g_free (constraint);
}

void
st_tooltip_set_constrain_func (ClutterStage          *stage,
                               StTooltipConstrainFunc constrain,
                               gpointer               data,
                               GDestroyNotify         destroy)
{
  TooltipConstraint *constraint = NULL;
  g_return_if_fail (CLUTTER_IS_STAGE (stage));

  if (constrain)
    {
      constraint = g_new (TooltipConstraint, 1);
      *constraint = (TooltipConstraint) { constrain, data, destroy };
    }

  g_object_set_qdata_full (G_OBJECT (stage), constraint_quark (),
                           constraint, tooltip_constraint_free);
}

const char *
st_tooltip_get_label (StTooltip *tooltip)
{
  g_return_val_if_fail (ST_IS_TOOLTIP (tooltip), NULL);
  StTooltipPrivate *priv = st_tooltip_get_instance_private (tooltip);
  return st_label_get_text (priv->label);
}

void
st_tooltip_set_label (StTooltip *tooltip,
                      const char *label)
{
  g_return_if_fail (ST_IS_TOOLTIP (tooltip));
  StTooltipPrivate *priv = st_tooltip_get_instance_private (tooltip);
  st_label_set_text (priv->label, label);
  g_object_notify_by_pspec (G_OBJECT (tooltip), properties[PROP_LABEL]);
}

ClutterActor *
st_tooltip_get_source (StTooltip *tooltip)
{
  g_return_val_if_fail (ST_IS_TOOLTIP (tooltip), NULL);
  StTooltipPrivate *priv = st_tooltip_get_instance_private (tooltip);
  return priv->source;
}

void
st_tooltip_set_source (StTooltip *tooltip,
                       ClutterActor *source)
{
  g_return_if_fail (ST_IS_TOOLTIP (tooltip));
  StTooltipPrivate *priv = st_tooltip_get_instance_private (tooltip);

  if (priv->source)
    g_object_remove_weak_pointer (G_OBJECT (priv->source), (gpointer *) &priv->source);
  priv->source = source;
  if (priv->source)
    g_object_add_weak_pointer (G_OBJECT (priv->source), (gpointer *) &priv->source);
}

static void
st_tooltip_get_property (GObject    *object,
                         guint       id,
                         GValue     *value,
                         GParamSpec *pspec)
{
  StTooltip *tooltip = ST_TOOLTIP (object);
  switch (id)
    {
    case PROP_LABEL:
      g_value_set_string (value, st_tooltip_get_label (tooltip));
      break;
    case PROP_SOURCE:
      g_value_set_object (value, st_tooltip_get_source (tooltip));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, id, pspec);
    }
}

static void
st_tooltip_set_property (GObject      *object,
                         guint         id,
                         const GValue *value,
                         GParamSpec   *pspec)
{
  StTooltip *tooltip = ST_TOOLTIP (object);
  switch (id)
    {
    case PROP_LABEL:
      st_tooltip_set_label (tooltip, g_value_get_string (value));
      break;
    case PROP_SOURCE:
      st_tooltip_set_source (tooltip, g_value_get_object (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, id, pspec);
    }
}

static void
st_tooltip_dispose (GObject *object)
{
  st_tooltip_set_source (ST_TOOLTIP (object), NULL);
  G_OBJECT_CLASS (st_tooltip_parent_class)->dispose (object);
}

static void
st_tooltip_get_preferred_width (ClutterActor *actor,
                                float         for_height,
                                float        *minimum,
                                float        *natural)
{
  StTooltipPrivate *priv = st_tooltip_get_instance_private (ST_TOOLTIP (actor));
  StThemeNode *node = st_widget_get_theme_node (ST_WIDGET (actor));

  st_theme_node_adjust_for_height (node, &for_height);
  clutter_actor_get_preferred_width (CLUTTER_ACTOR (priv->label), for_height, minimum, natural);
  st_theme_node_adjust_preferred_width (node, minimum, natural);
}

static void
st_tooltip_get_preferred_height (ClutterActor *actor,
                                 float         for_width,
                                 float        *minimum,
                                 float        *natural)
{
  StTooltipPrivate *priv = st_tooltip_get_instance_private (ST_TOOLTIP (actor));
  StThemeNode *node = st_widget_get_theme_node (ST_WIDGET (actor));

  st_theme_node_adjust_for_width (node, &for_width);
  clutter_actor_get_preferred_height (CLUTTER_ACTOR (priv->label), for_width, minimum, natural);
  st_theme_node_adjust_preferred_height (node, minimum, natural);
}

static void
st_tooltip_allocate (ClutterActor          *actor,
                     const ClutterActorBox *allocation,
                     ClutterAllocationFlags flags)
{
  StTooltipPrivate *priv = st_tooltip_get_instance_private (ST_TOOLTIP (actor));
  StThemeNode *node = st_widget_get_theme_node (ST_WIDGET (actor));
  ClutterActorBox label_allocation;

  clutter_actor_set_allocation (actor, allocation, flags);
  st_theme_node_get_content_box (node, allocation, &label_allocation);
  clutter_actor_allocate (CLUTTER_ACTOR (priv->label), &label_allocation, flags);
}

static void
st_tooltip_show (ClutterActor *actor)
{
  StTooltip *tooltip = ST_TOOLTIP (actor);
  ClutterActor *source = st_tooltip_get_source (tooltip);
  ClutterActor *stage = clutter_actor_get_stage (actor);

  if (source && stage)
    {
      float x, y, source_width, source_height, width, height;
      st_widget_ensure_style (ST_WIDGET (actor));
      clutter_actor_get_size (actor, &width, &height);
      clutter_actor_get_transformed_position (source, &x, &y);
      clutter_actor_get_transformed_size (source, &source_width, &source_height);

      graphene_rect_t bounds = GRAPHENE_RECT_INIT (
        (int) (x + (source_width - width) * 0.5f), (int) (y + source_height),
        ceilf (width), ceilf (height));
      graphene_rect_t adjusted = bounds;
      TooltipConstraint *constraint = g_object_get_qdata (G_OBJECT (stage), constraint_quark ());
      if (constraint)
        constraint->constrain (tooltip, &bounds, &adjusted, constraint->data);

      clutter_actor_set_anchor_point (actor, -adjusted.origin.x, -adjusted.origin.y);
    }

  CLUTTER_ACTOR_CLASS (st_tooltip_parent_class)->show (actor);
}

static void
st_tooltip_class_init (StTooltipClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  ClutterActorClass *actor_class = CLUTTER_ACTOR_CLASS (klass);
  object_class->dispose = st_tooltip_dispose;
  object_class->get_property = st_tooltip_get_property;
  object_class->set_property = st_tooltip_set_property;
  actor_class->allocate = st_tooltip_allocate;
  actor_class->get_preferred_width = st_tooltip_get_preferred_width;
  actor_class->get_preferred_height = st_tooltip_get_preferred_height;
  actor_class->show = st_tooltip_show;

  properties[PROP_LABEL] =
    g_param_spec_string ("label", "Label", "Label of the tooltip",
                         NULL, G_PARAM_READWRITE);
  properties[PROP_SOURCE] =
    g_param_spec_object ("source", "Source", "Actor on the stage the tooltip applies to",
                         CLUTTER_TYPE_ACTOR, G_PARAM_READWRITE);
  g_object_class_install_properties (object_class, N_PROPS, properties);
}

static void
st_tooltip_init (StTooltip *tooltip)
{
  StTooltipPrivate *priv = st_tooltip_get_instance_private (tooltip);
  priv->label = ST_LABEL (st_label_new (NULL));
  clutter_actor_add_child (CLUTTER_ACTOR (tooltip), CLUTTER_ACTOR (priv->label));
  g_object_set (tooltip, "show-on-set-parent", FALSE, NULL);
}
