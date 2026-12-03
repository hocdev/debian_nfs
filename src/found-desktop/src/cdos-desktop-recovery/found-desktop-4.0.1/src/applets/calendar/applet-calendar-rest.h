/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <glib-object.h>

G_BEGIN_DECLS

#define APPLET_TYPE_CALENDAR_REST (applet_calendar_rest_get_type ())
G_DECLARE_FINAL_TYPE (AppletCalendarRest, applet_calendar_rest, APPLET, CALENDAR_REST, GObject)

gint applet_calendar_rest_is_rest_day (AppletCalendarRest *self, GDateTime *date);

G_END_DECLS
