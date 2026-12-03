#pragma once

#include <glib-object.h>

G_BEGIN_DECLS

typedef struct _CdosDbus CdosDbus;

GType cdos_dbus_get_type (void);
CdosDbus *cdos_dbus_get_default (void);

G_END_DECLS
