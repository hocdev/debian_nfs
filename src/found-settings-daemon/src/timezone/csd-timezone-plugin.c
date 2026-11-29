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

#include "config.h"

#include <glib/gi18n-lib.h>
#include <gmodule.h>

#include "cdos-settings-plugin.h"
#include "csd-timezone-plugin.h"
#include "csd-datetime-manager.h"

struct CsdTimezonePluginPrivate {
        CsdDatetimeManager *manager;
};

#define CSD_TIMEZONE_PLUGIN_GET_PRIVATE(object) (G_TYPE_INSTANCE_GET_PRIVATE ((object), CSD_TYPE_TIMEZONE_PLUGIN, CsdTimezonePluginPrivate))

CDOS_SETTINGS_PLUGIN_REGISTER (CsdTimezonePlugin, csd_timezone_plugin)

static void
csd_timezone_plugin_init (CsdTimezonePlugin *plugin)
{
        plugin->priv = CSD_TIMEZONE_PLUGIN_GET_PRIVATE (plugin);

        g_debug ("CsdTimezonePlugin initializing");

        plugin->priv->manager = csd_datetime_manager_new ();
}

static void
csd_timezone_plugin_finalize (GObject *object)
{
        CsdTimezonePlugin *plugin;

        g_return_if_fail (object != NULL);
        g_return_if_fail (CSD_IS_TIMEZONE_PLUGIN (object));

        g_debug ("CsdTimezonePlugin finalizing");

        plugin = CSD_TIMEZONE_PLUGIN (object);

        g_return_if_fail (plugin->priv != NULL);

        if (plugin->priv->manager != NULL) {
                g_object_unref (plugin->priv->manager);
        }

        G_OBJECT_CLASS (csd_timezone_plugin_parent_class)->finalize (object);
}

static void
impl_activate (CdosSettingsPlugin *plugin)
{
        gboolean res;
        GError  *error;

        g_debug ("Activating timezone plugin");

        error = NULL;
        res = csd_datetime_manager_start (CSD_TIMEZONE_PLUGIN (plugin)->priv->manager, &error);
        if (! res) {
                g_warning ("Unable to start timezone manager: %s", error->message);
                g_error_free (error);
        }
}

static void
impl_deactivate (CdosSettingsPlugin *plugin)
{
        g_debug ("Deactivating timezone plugin");
        csd_datetime_manager_stop (CSD_TIMEZONE_PLUGIN (plugin)->priv->manager);
}

static void
csd_timezone_plugin_class_init (CsdTimezonePluginClass *klass)
{
        GObjectClass           *object_class = G_OBJECT_CLASS (klass);
        CdosSettingsPluginClass *plugin_class = CDOS_SETTINGS_PLUGIN_CLASS (klass);

        object_class->finalize = csd_timezone_plugin_finalize;

        plugin_class->activate = impl_activate;
        plugin_class->deactivate = impl_deactivate;

        g_type_class_add_private (klass, sizeof (CsdTimezonePluginPrivate));
}
