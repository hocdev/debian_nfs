/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
/*
 * Copyright (c) 2012 Giovanni Campagna <scampa.giovanni@gmail.com>
 *
 * The Control Center is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 *
 * The Control Center is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
 * or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with the Control Center; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Author: Thomas Wood <thos@gnome.org>
 */

#include <gio/gdesktopappinfo.h>
#include <selinux/selinux.h>

#include "cc-panel-loader.h"

static const char *const panels[] = {
  "background",
  "font",
  "theme",
  "datetime",
  "default-apps",
  "performance-mode",
  "display",
  "display-mate",
  "info-overview",
  "info-privacy",
  "info-protocol",
  "keyboard",
  "lock",
  "mouse",
  "network",
  "wifi",
  "notifications",
  "online-accounts",
  "power",
  "printers",
  "region",
  "remote",
  "search",
  "sound",
  "universal-access",
  "usage",
  "user-accounts",
  "wacom",
};

static const char *const selinux_hidden_panels[] = {
  "microphone", "camera", "sharing", "universal-access", "bluetooth", NULL
};

static const char *const categories[] = {
  [CC_CATEGORY_CONNECTIVITY] = "X-FOUND-ConnectSettings",
  [CC_CATEGORY_PERSONALIZATION] = "X-FOUND-CustomSettings",
  [CC_CATEGORY_ACCOUNT] = "X-FOUND-AccountSettings",
  [CC_CATEGORY_HARDWARE] = "X-FOUND-RegionSettings",
  [CC_CATEGORY_PRIVACY] = "X-FOUND-PrivacySettings",
  [CC_CATEGORY_INFORMATION] = "X-FOUND-InfoSettings",
  [CC_CATEGORY_DEVICES] = "X-FOUND-DeviceSettings",
  [CC_CATEGORY_DETAILS] = "X-FOUND-SystemSettings",
};

void
cc_panel_loader_fill_model (CcShellModel *model)
{
  GSettingsSchemaSource *source = g_settings_schema_source_get_default ();
  g_autoptr(GSettingsSchema) schema =
    source ? g_settings_schema_source_lookup (source, "org.gnome.ControlCenter", TRUE) : NULL;
  g_autoptr(GSettings) settings = NULL;
  g_auto(GStrv) disabled = NULL;
  gboolean selinux_enabled = is_selinux_enabled () > 0;

  if (schema && g_settings_schema_has_key (schema, "disabled-panels"))
    {
      settings = g_settings_new_full (schema, NULL, NULL);
      disabled = g_settings_get_strv (settings, "disabled-panels");
    }

  for (gsize i = 0; i < G_N_ELEMENTS (panels); i++)
    {
      const char *panel = panels[i];
      g_autofree char *desktop_id = NULL;
      g_autoptr(GDesktopAppInfo) app = NULL;
      g_auto(GStrv) app_categories = NULL;
      const char *category_list;

      if ((selinux_enabled && g_strv_contains (selinux_hidden_panels, panel)) ||
          (disabled && g_strv_contains ((const char *const *) disabled, panel)))
        continue;

      desktop_id = g_strconcat ("found-", panel, "-panel.desktop", NULL);
      app = g_desktop_app_info_new (desktop_id);
      if (!app)
        continue;

      category_list = g_desktop_app_info_get_categories (app);
      if (!category_list)
        continue;

      app_categories = g_strsplit (category_list, ";", -1);
      for (gsize j = 0; j < G_N_ELEMENTS (categories); j++)
        {
          if (g_strv_contains ((const char *const *) app_categories, categories[j]))
            {
              cc_shell_model_add_item (model, j, G_APP_INFO (app), panel);
              break;
            }
        }
    }
}
