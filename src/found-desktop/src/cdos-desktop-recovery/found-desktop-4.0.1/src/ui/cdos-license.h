#pragma once

#include <glib-object.h>

G_BEGIN_DECLS

typedef struct _CdosLicense CdosLicense;

GType cdos_license_get_type (void);
CdosLicense *cdos_license_get_default (void);
gint cdos_license_get_status (CdosLicense *license);

G_END_DECLS
