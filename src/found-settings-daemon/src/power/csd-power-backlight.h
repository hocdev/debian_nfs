/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <gio/gio.h>

gchar **get_helper_environ (void);
gint gsd_power_backlight_abs_to_percentage (gint min, gint max, gint value);
gint gsd_power_backlight_percentage_to_abs (gint min, gint max, gint value);
gint backlight_get_abs (GError **error);
gint backlight_get_min (GError **error);
gint backlight_get_max (GError **error);
gint backlight_get_percentage (GError **error);
gboolean backlight_set_percentage (gint *value, GError **error);
gint backlight_step_up (GError **error);
gint backlight_step_down (GError **error);
gboolean backlight_set_abs (gint value, GError **error);
gboolean backlight_get_status (void);
gboolean csd_has_sys_backlight (void);
gint csd_backlight_helper_get_dmi_chassis_type (void);
gboolean csd_backlight_helper_get_dmi_product_name_type (void);
gchar *get_kbd_backlight_dir_path (void);
gboolean cdos_util_spawn_command_line (const gchar *command);
void notify_low_battery (const gchar *icon, const gchar *message);
