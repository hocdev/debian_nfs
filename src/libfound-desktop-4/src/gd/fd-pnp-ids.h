/* -*- Mode: C; tab-width: 8; indent-tabs-mode: t; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2009-2010 Richard Hughes <richard@hughsie.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#ifndef __GNOME_PNP_IDS_H
#define __GNOME_PNP_IDS_H

#include <glib-object.h>

G_BEGIN_DECLS

#define FD_TYPE_PNP_IDS                 (fd_pnp_ids_get_type ())
#define FD_PNP_IDS(o)                   (G_TYPE_CHECK_INSTANCE_CAST ((o), FD_TYPE_PNP_IDS, FdPnpIds))
#define FD_PNP_IDS_CLASS(k)             (G_TYPE_CHECK_CLASS_CAST((k), FD_TYPE_PNP_IDS, FdPnpIdsClass))
#define FD_IS_PNP_IDS(o)                (G_TYPE_CHECK_INSTANCE_TYPE ((o), FD_TYPE_PNP_IDS))
#define FD_IS_PNP_IDS_CLASS(k)          (G_TYPE_CHECK_CLASS_TYPE ((k), FD_TYPE_PNP_IDS))
#define FD_PNP_IDS_GET_CLASS(o)         (G_TYPE_INSTANCE_GET_CLASS ((o), FD_TYPE_PNP_IDS, FdPnpIdsClass))
#define FD_PNP_IDS_ERROR                (fd_pnp_ids_error_quark ())

typedef struct _GnomePnpIdsPrivate        FdPnpIdsPrivate;
typedef struct _GnomePnpIds               FdPnpIds;
typedef struct _GnomePnpIdsClass          FdPnpIdsClass;

struct _GnomePnpIds
{
         GObject                         parent;
         FdPnpIdsPrivate             *priv;
};

struct _GnomePnpIdsClass
{
        GObjectClass    parent_class;
};

G_DEFINE_AUTOPTR_CLEANUP_FUNC(FdPnpIds, g_object_unref)

GType            fd_pnp_ids_get_type                    (void);
FdPnpIds     *fd_pnp_ids_new                         (void);
gchar           *fd_pnp_ids_get_pnp_id                  (FdPnpIds            *pnp_ids,
                                                            const gchar            *pnp_id);

G_END_DECLS

#endif /* __GNOME_PNP_IDS_H */

