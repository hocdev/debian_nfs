#ifndef __CDOS_INDICATOR_MANAGER_H__
#define __CDOS_INDICATOR_MANAGER_H__

#include <glib.h>
#include <glib-object.h>

G_BEGIN_DECLS

#define CDOS_TYPE_INDICATOR_MANAGER (cdos_indicator_manager_get_type ())
G_DECLARE_FINAL_TYPE (CdosIndicatorManager, cdos_indicator_manager, CDOS, INDICATOR_MANAGER, GObject)

CdosIndicatorManager *cdos_indicator_manager_get_default (void);

G_END_DECLS
#endif // __CDOS_INDICATOR_MANAGER_H__
