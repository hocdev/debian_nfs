#pragma once

#include "st.h"

G_BEGIN_DECLS

typedef struct _CdosPowerDialog CdosPowerDialog;

GType cdos_power_dialog_get_type (void);
CdosPowerDialog *cdos_power_dialog_new (void);
CdosPowerDialog *cdos_power_dialog_get (void);
gboolean cdos_power_dialog_run (gint action);
gboolean cdos_power_dialog_get_active (void);

G_END_DECLS
