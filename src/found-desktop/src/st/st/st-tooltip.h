/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include "st-widget.h"

G_BEGIN_DECLS

#define ST_TYPE_TOOLTIP (st_tooltip_get_type ())
G_DECLARE_FINAL_TYPE (StTooltip, st_tooltip, ST, TOOLTIP, StWidget)

typedef void (*StTooltipConstrainFunc) (StTooltip             *tooltip,
                                        const graphene_rect_t *bounds,
                                        graphene_rect_t       *adjusted_bounds,
                                        gpointer               data);

const char *st_tooltip_get_label (StTooltip *tooltip);
void st_tooltip_set_label (StTooltip *tooltip, const char *label);
ClutterActor *st_tooltip_get_source (StTooltip *tooltip);
void st_tooltip_set_source (StTooltip *tooltip, ClutterActor *source);
void st_tooltip_set_constrain_func (ClutterStage          *stage,
                                    StTooltipConstrainFunc constrain,
                                    gpointer               data,
                                    GDestroyNotify         destroy);

G_END_DECLS
