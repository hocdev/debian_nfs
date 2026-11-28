/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2007 William Jon McCann <mccann@jhu.edu>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street - Suite 500, Boston, MA 02110-1335, USA.
 *
 */

#ifndef __CSD_RFKILL_PLUGIN_H__
#define __CSD_RFKILL_PLUGIN_H__

#include <glib.h>
#include <glib-object.h>
#include <gmodule.h>

#include "cdos-settings-plugin.h"

G_BEGIN_DECLS

#define CSD_TYPE_RFKILL_PLUGIN                (csd_rfkill_plugin_get_type ())
#define CSD_RFKILL_PLUGIN(o)                  (G_TYPE_CHECK_INSTANCE_CAST ((o), CSD_TYPE_RFKILL_PLUGIN, CsdRfkillPlugin))
#define CSD_RFKILL_PLUGIN_CLASS(k)            (G_TYPE_CHECK_CLASS_CAST((k), CSD_TYPE_RFKILL_PLUGIN, CsdRfkillPluginClass))
#define CSD_IS_RFKILL_PLUGIN(o)               (G_TYPE_CHECK_INSTANCE_TYPE ((o), CSD_TYPE_RFKILL_PLUGIN))
#define CSD_IS_RFKILL_PLUGIN_CLASS(k)         (G_TYPE_CHECK_CLASS_TYPE ((k), CSD_TYPE_RFKILL_PLUGIN))
#define CSD_RFKILL_PLUGIN_GET_CLASS(o)        (G_TYPE_INSTANCE_GET_CLASS ((o), CSD_TYPE_RFKILL_PLUGIN, CsdRfkillPluginClass))

typedef struct CsdRfkillPluginPrivate CsdRfkillPluginPrivate;

typedef struct
{
        CdosSettingsPlugin    parent;
        CsdRfkillPluginPrivate *priv;
} CsdRfkillPlugin;

typedef struct
{
        CdosSettingsPluginClass parent_class;
} CsdRfkillPluginClass;

GType   csd_rfkill_plugin_get_type            (void) G_GNUC_CONST;

/* All the plugins must implement this function */
G_MODULE_EXPORT GType register_cinnamon_settings_plugin (GTypeModule *module);

G_END_DECLS

#endif /* __CSD_RFKILL_PLUGIN_H__ */
