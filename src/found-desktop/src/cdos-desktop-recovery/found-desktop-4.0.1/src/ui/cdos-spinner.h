/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "st.h"

G_BEGIN_DECLS

#define CDOS_TYPE_SPINNER (cdos_spinner_get_type ())
G_DECLARE_FINAL_TYPE (CdosSpinner, cdos_spinner, CDOS, SPINNER, StWidget)

CdosSpinner *cdos_spinner_new (const gchar *filename);
void cdos_spinner_set_frame_rate (CdosSpinner *spinner, guint interval_ms);
void cdos_spinner_start (CdosSpinner *spinner);
void cdos_spinner_stop (CdosSpinner *spinner);

G_END_DECLS
