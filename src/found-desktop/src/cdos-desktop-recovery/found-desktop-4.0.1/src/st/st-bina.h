/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
/*
 * st-bin.h: Basic container actor
 *
 * Copyright 2009, 2008 Intel Corporation.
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

#if !defined(ST_H_INSIDE) && !defined(ST_COMPILATION)
#error "Only <st/st.h> can be included directly.h"
#endif

#ifndef __ST_BINA_H__
#define __ST_BINA_H__

#include <st/st-types.h>
#include <st/st-widget.h>

G_BEGIN_DECLS

#define ST_TYPE_BINA                   (st_bina_get_type ())
#define ST_BINA(obj)                   (G_TYPE_CHECK_INSTANCE_CAST ((obj), ST_TYPE_BINA, StBina))
#define ST_IS_BINA(obj)                (G_TYPE_CHECK_INSTANCE_TYPE ((obj), ST_TYPE_BINA))
#define ST_BINA_CLASS(klass)           (G_TYPE_CHECK_CLASS_CAST ((klass), ST_TYPE_BINA, StBinaClass))
#define ST_IS_BINA_CLASS(klass)        (G_TYPE_CHECK_CLASS_TYPE ((klass), ST_TYPE_BINA))
#define ST_BINA_GET_CLASS(obj)         (G_TYPE_INSTANCE_GET_CLASS ((obj), ST_TYPE_BINA, StBinaClass))

typedef struct _StBina                 StBina;
typedef struct _StBinaPrivate          StBinaPrivate;
typedef struct _StBinaClass            StBinaClass;

/**
 * StBina:
 *
 * 只含私有数据的StBina结构体
 */
struct _StBina
{
  /*< private >*/
  StWidget parent_instance;

  StBinaPrivate *priv;
};

/**
 * StBinaClass:
 *
 * 只含私有数据的StBinaClass结构体
 */
struct _StBinaClass
{
  /*< private >*/
  StWidgetClass parent_class;
};

GType st_bina_get_type (void) G_GNUC_CONST;

StWidget   *  st_bina_new           (void);
void st_bina_set_child (StBina *bin, ClutterActor *child);
GList *st_bina_get_children     (StBina        *bin);
void          st_bina_set_alignment (StBina        *bin,
                                    StAlign       x_align,
                                    StAlign       y_align);
void          st_bina_get_alignment (StBina        *bin,
                                    StAlign      *x_align,
                                    StAlign      *y_align);
void          st_bina_set_fill      (StBina        *bin,
                                    gboolean      x_fill,
                                    gboolean      y_fill);
void          st_bina_get_fill      (StBina        *bin,
                                    gboolean     *x_fill,
                                    gboolean     *y_fill);

G_END_DECLS

#endif /* __ST_BINA_H__ */
