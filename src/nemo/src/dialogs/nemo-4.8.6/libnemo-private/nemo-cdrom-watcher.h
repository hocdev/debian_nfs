/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <gio/gio.h>

#define NEMO_TYPE_CDROM_WATCHER (nemo_cdrom_watcher_get_type ())
#define NEMO_CDROM_WATCHER(obj) (G_TYPE_CHECK_INSTANCE_CAST ((obj), NEMO_TYPE_CDROM_WATCHER, NemoCdromWatcher))
#define NEMO_IS_CDROM_WATCHER(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), NEMO_TYPE_CDROM_WATCHER))

typedef struct _NemoCdromWatcher NemoCdromWatcher;

GType nemo_cdrom_watcher_get_type (void) G_GNUC_CONST;

NemoCdromWatcher *nemo_cdrom_watcher_get_default (void);
gboolean nemo_cdrom_watcher_get_size (NemoCdromWatcher *watcher,
                                      const char *device_id,
                                      guint64 *total,
                                      guint64 *free_space,
                                      guint64 *used);
