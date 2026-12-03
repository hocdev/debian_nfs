/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "nemo-cdrom-watcher.h"

typedef struct {
	guint64 total;
	guint64 free_space;
} DiscSize;

typedef struct {
	NemoCdromWatcher *watcher;
	char *device;
	guint generation;
} DiscQuery;

typedef struct {
	GVolumeMonitor *monitor;
	GHashTable *sizes;
	guint generation;
} NemoCdromWatcherPrivate;

struct _NemoCdromWatcher {
	GObject parent_instance;
	NemoCdromWatcherPrivate *priv;
};

typedef struct {
	GObjectClass parent_class;
	void (*changed) (NemoCdromWatcher *watcher, const char *device);
	void (*error) (NemoCdromWatcher *watcher, const char *device);
} NemoCdromWatcherClass;

G_DEFINE_TYPE_WITH_PRIVATE (NemoCdromWatcher, nemo_cdrom_watcher, G_TYPE_OBJECT)

enum {
	CHANGED,
	ERROR,
	N_SIGNALS
};

static guint signals[N_SIGNALS];

static void
disc_query_done (GObject *object,
                 GAsyncResult *result,
                 gpointer data)
{
	DiscQuery *query = data;
	NemoCdromWatcher *self = query->watcher;
	g_autoptr (GFileInfo) info = g_file_query_filesystem_info_finish (G_FILE (object), result, NULL);

	if (query->generation == self->priv->generation) {
		if (info != NULL &&
		    g_file_info_has_attribute (info, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE)) {
			DiscSize *size = g_new (DiscSize, 1);

			size->total = g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE);
			size->free_space = MIN (size->total, g_file_info_get_attribute_uint64 (
				info, G_FILE_ATTRIBUTE_FILESYSTEM_FREE));
			g_hash_table_replace (self->priv->sizes, g_strdup (query->device), size);
			g_signal_emit (self, signals[CHANGED], 0, query->device);
		} else {
			g_signal_emit (self, signals[ERROR], 0, query->device);
		}
	}

	g_object_unref (self);
	g_free (query->device);
	g_free (query);
}

static void
refresh_mounts (NemoCdromWatcher *self)
{
	GList *mounts = g_volume_monitor_get_mounts (self->priv->monitor);

	self->priv->generation++;
	g_autoptr (GPtrArray) old_devices = g_ptr_array_new_with_free_func (g_free);
	GHashTableIter iter;
	gpointer key;
	g_hash_table_iter_init (&iter, self->priv->sizes);
	while (g_hash_table_iter_next (&iter, &key, NULL)) {
		g_ptr_array_add (old_devices, g_strdup (key));
	}
	g_hash_table_remove_all (self->priv->sizes);

	for (GList *link = mounts; link != NULL; link = link->next) {
		GMount *mount = link->data;
		g_autoptr (GVolume) volume = g_mount_get_volume (mount);
		g_autofree char *device = volume != NULL ?
			g_volume_get_identifier (volume, G_VOLUME_IDENTIFIER_KIND_UNIX_DEVICE) : NULL;

		if (device != NULL && g_str_has_prefix (device, "/dev/sr")) {
			g_autoptr (GFile) root = g_mount_get_root (mount);
			DiscQuery *query = g_new (DiscQuery, 1);
			query->watcher = g_object_ref (self);
			query->device = g_steal_pointer (&device);
			query->generation = self->priv->generation;
			g_file_query_filesystem_info_async (root,
			                                    G_FILE_ATTRIBUTE_FILESYSTEM_SIZE ","
			                                    G_FILE_ATTRIBUTE_FILESYSTEM_FREE,
			                                    G_PRIORITY_DEFAULT, NULL, disc_query_done, query);
		}
	}
	g_list_free_full (mounts, g_object_unref);

	for (guint i = 0; i < old_devices->len; i++) {
		g_signal_emit (self, signals[CHANGED], 0, g_ptr_array_index (old_devices, i));
	}
}

static void
mount_changed (GVolumeMonitor *monitor, GMount *mount, NemoCdromWatcher *self)
{
	(void) monitor;
	(void) mount;
	refresh_mounts (self);
}

static void
nemo_cdrom_watcher_init (NemoCdromWatcher *self)
{
	self->priv = nemo_cdrom_watcher_get_instance_private (self);
	self->priv->sizes = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
	self->priv->monitor = g_volume_monitor_get ();
	g_signal_connect_object (self->priv->monitor, "mount-added", G_CALLBACK (mount_changed), self, 0);
	g_signal_connect_object (self->priv->monitor, "mount-removed", G_CALLBACK (mount_changed), self, 0);
	g_signal_connect_object (self->priv->monitor, "mount-changed", G_CALLBACK (mount_changed), self, 0);
	refresh_mounts (self);
}

static void
nemo_cdrom_watcher_finalize (GObject *object)
{
	NemoCdromWatcher *self = NEMO_CDROM_WATCHER (object);

	g_clear_object (&self->priv->monitor);
	g_hash_table_unref (self->priv->sizes);
	G_OBJECT_CLASS (nemo_cdrom_watcher_parent_class)->finalize (object);
}

static void
nemo_cdrom_watcher_class_init (NemoCdromWatcherClass *klass)
{
	G_OBJECT_CLASS (klass)->finalize = nemo_cdrom_watcher_finalize;
	signals[CHANGED] = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
	                                 G_STRUCT_OFFSET (NemoCdromWatcherClass, changed),
	                                 NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
	signals[ERROR] = g_signal_new ("error", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
	                               G_STRUCT_OFFSET (NemoCdromWatcherClass, error),
	                               NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

NemoCdromWatcher *
nemo_cdrom_watcher_get_default (void)
{
	static NemoCdromWatcher *watcher;

	if (watcher == NULL) {
		watcher = g_object_new (NEMO_TYPE_CDROM_WATCHER, NULL);
	}

	return watcher;
}

gboolean
nemo_cdrom_watcher_get_size (NemoCdromWatcher *watcher,
                             const char *device_id,
                             guint64 *total,
                             guint64 *free_space,
                             guint64 *used)
{
	g_return_val_if_fail (NEMO_IS_CDROM_WATCHER (watcher), FALSE);
	g_return_val_if_fail (device_id != NULL, FALSE);
	const DiscSize *size = g_hash_table_lookup (watcher->priv->sizes, device_id);
	if (size == NULL) {
		return FALSE;
	}

	if (total != NULL) {
		*total = size->total;
	}
	if (free_space != NULL) {
		*free_space = size->free_space;
	}
	if (used != NULL) {
		*used = size->total - size->free_space;
	}
	return TRUE;
}
