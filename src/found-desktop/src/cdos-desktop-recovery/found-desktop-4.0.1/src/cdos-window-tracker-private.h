/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
#ifndef __CDOS_WINDOW_TRACKER_PRIVATE_H__
#define __CDOS_WINDOW_TRACKER_PRIVATE_H__

#include "cdos-window-tracker.h"

void _cdos_window_tracker_add_child_process_app (CdosWindowTracker *tracker, GPid pid, CdosApp *app);

#endif
