/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib-object.h>

#define MANAGER_METHOD(prefix, name) MANAGER_METHOD_EXPAND (prefix, name)
#define MANAGER_METHOD_EXPAND(prefix, name) prefix##_manager_##name

typedef struct PluginManager PluginManager;

#define MANAGER PluginManager
#define NEW MANAGER_METHOD (MANAGER_PREFIX, new)
#define START MANAGER_METHOD (MANAGER_PREFIX, start)
#define STOP MANAGER_METHOD (MANAGER_PREFIX, stop)

PluginManager *NEW (void);
gboolean START (PluginManager *manager, GError **error);
void STOP (PluginManager *manager);

#include "test-plugin.h"
