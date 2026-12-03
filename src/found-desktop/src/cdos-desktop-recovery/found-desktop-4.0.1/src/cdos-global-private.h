/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
#ifndef __CINNAMON_GLOBAL_PRIVATE_H__
#define __CINNAMON_GLOBAL_PRIVATE_H__

#include "cdos-global.h"


void _cdos_global_init (const char *first_property_name, ...);
void _cdos_global_set_plugin (CdosGlobal *global, MetaPlugin *plugin);

gboolean _cdos_global_check_xdnd_event (CdosGlobal *global, XEvent *xev);

#endif /* __CDOS_GLOBAL_PRIVATE_H__ */
