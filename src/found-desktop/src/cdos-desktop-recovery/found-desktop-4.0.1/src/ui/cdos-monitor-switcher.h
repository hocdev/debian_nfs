#ifndef __CDOS_MONITOR_SWITCHER_H__
#define __CDOS_MONITOR_SWITCHER_H__

#include <glib.h>
#include "st.h"

G_BEGIN_DECLS

#define CDOS_TYPE_MONITOR_SWITCHER (cdos_monitor_switcher_get_type ())
G_DECLARE_FINAL_TYPE (CdosMonitorSwitcher, cdos_monitor_switcher, CDOS, MONITOR_SWITCHER, StWidget)

CdosMonitorSwitcher *cdos_monitor_switcher_get_default (void);

G_END_DECLS
void cdos_monitor_switcher_show (CdosMonitorSwitcher *self);
void cdos_monitor_switcher_close (CdosMonitorSwitcher *self);

#endif // __CDOS_MONITOR_SWITCHER_H__
