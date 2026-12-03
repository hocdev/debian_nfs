#pragma once

#include "cdos-icon-applet.h"

G_BEGIN_DECLS

GType cdos_feedback_get_type (void);
CdosApplet *applet_feedback_main (MetaData *metadata, StSide orientation);

G_END_DECLS
