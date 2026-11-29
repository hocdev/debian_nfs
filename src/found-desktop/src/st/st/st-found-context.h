#pragma once

#include <clutter/clutter.h>
#include <gio/gio.h>

ClutterActor *st_get_ui_root (ClutterStage *stage);
void st_set_ui_root (ClutterStage *stage, ClutterActor *container);
GSettings *_st_get_cdos_settings (void);
