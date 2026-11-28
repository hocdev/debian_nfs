/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2007 William Jon McCann <mccann@jhu.edu>
 * Copyright (C) 2010,2011 Red Hat, Inc.
 *
 * Author: Bastien Nocera <hadess@hadess.net>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street - Suite 500, Boston, MA 02110-1335, USA.
 *
 */

#include "config.h"

#include <fcntl.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <gdk/gdk.h>
#include <gdk/gdkx.h>
#include <gudev/gudev.h>

#include <X11/extensions/randr.h>

#include "csd-input-helper.h"
#include "csd-orientation-manager.h"

typedef enum {
        ORIENTATION_UNDEFINED,
        ORIENTATION_NORMAL,
        ORIENTATION_BOTTOM_UP,
        ORIENTATION_LEFT_UP,
        ORIENTATION_RIGHT_UP
} OrientationUp;

#define CSD_ORIENTATION_MANAGER_GET_PRIVATE(o) (G_TYPE_INSTANCE_GET_PRIVATE ((o), CSD_TYPE_ORIENTATION_MANAGER, CsdOrientationManagerPrivate))

struct CsdOrientationManagerPrivate
{
        guint start_idle_id;
        guint mpu_timer_id;
        guint registration_id;

        /* Accelerometer */
        char *sysfs_path;
        OrientationUp prev_orientation;
        char *mpu_accel_x;
        char *mpu_accel_y;
        gboolean mpu_first_read;

        /* DBus */
        GDBusNodeInfo   *introspection_data;
        GDBusConnection *connection;
        GDBusProxy      *xrandr_proxy;
        GCancellable    *cancellable;
        GCancellable    *startup;

        /* Notifications */
        GUdevClient *client;
        GSettings *settings;
        gboolean orientation_lock;
};

#define CONF_SCHEMA "org.cdos.settings-daemon.peripherals.touchscreen"
#define ORIENTATION_LOCK_KEY "orientation-lock"

#define CSD_DBUS_PATH "/org/cdos/SettingsDaemon"
#define CSD_ORIENTATION_DBUS_PATH CSD_DBUS_PATH "/Orientation"

static const gchar introspection_xml[] =
"<node>"
"  <interface name='org.freedesktop.SettingsDaemon.Orientation'>"
"    <annotation name='org.freedesktop.DBus.GLib.CSymbol' value='csd_orientation_manager'/>"
"  </interface>"
"</node>";

static void     csd_orientation_manager_class_init  (CsdOrientationManagerClass *klass);
static void     csd_orientation_manager_init        (CsdOrientationManager      *orientation_manager);
static void     csd_orientation_manager_finalize    (GObject                    *object);

G_DEFINE_TYPE (CsdOrientationManager, csd_orientation_manager, G_TYPE_OBJECT)

static gpointer manager_object = NULL;

#define MPU_THRESHOLD 12000
#define MPU_POLL_INTERVAL 1

static gboolean mpu_timer(CsdOrientationManager *manager);

static GObject *
csd_orientation_manager_constructor (GType                     type,
                               guint                      n_construct_properties,
                               GObjectConstructParam     *construct_properties)
{
        CsdOrientationManager      *orientation_manager;

        orientation_manager = CSD_ORIENTATION_MANAGER (G_OBJECT_CLASS (csd_orientation_manager_parent_class)->constructor (type,
                                                                                                         n_construct_properties,
                                                                                                         construct_properties));

        return G_OBJECT (orientation_manager);
}

static void
csd_orientation_manager_dispose (GObject *object)
{
        G_OBJECT_CLASS (csd_orientation_manager_parent_class)->dispose (object);
}

static void
csd_orientation_manager_class_init (CsdOrientationManagerClass *klass)
{
        GObjectClass   *object_class = G_OBJECT_CLASS (klass);

        object_class->constructor = csd_orientation_manager_constructor;
        object_class->dispose = csd_orientation_manager_dispose;
        object_class->finalize = csd_orientation_manager_finalize;

        g_type_class_add_private (klass, sizeof (CsdOrientationManagerPrivate));
}

static void
csd_orientation_manager_init (CsdOrientationManager *manager)
{
        manager->priv = CSD_ORIENTATION_MANAGER_GET_PRIVATE (manager);
        manager->priv->prev_orientation = ORIENTATION_UNDEFINED;
}

static Rotation
orientation_to_rotation (OrientationUp    orientation)
{
        switch (orientation) {
        case ORIENTATION_NORMAL:
                return RR_Rotate_0;
        case ORIENTATION_BOTTOM_UP:
                return RR_Rotate_180;
        case ORIENTATION_LEFT_UP:
                return RR_Rotate_90;
        case ORIENTATION_RIGHT_UP:
                return RR_Rotate_270;
        default:
                g_assert_not_reached ();
        }
}

static OrientationUp
orientation_from_string (const char *orientation)
{
        if (g_strcmp0 (orientation, "normal") == 0)
                return ORIENTATION_NORMAL;
        if (g_strcmp0 (orientation, "bottom-up") == 0)
                return ORIENTATION_BOTTOM_UP;
        if (g_strcmp0 (orientation, "left-up") == 0)
                return ORIENTATION_LEFT_UP;
        if (g_strcmp0 (orientation, "right-up") == 0)
                return ORIENTATION_RIGHT_UP;

        return ORIENTATION_UNDEFINED;
}

static const char *
orientation_to_string (OrientationUp o)
{
        switch (o) {
        case ORIENTATION_UNDEFINED:
                return "undefined";
        case ORIENTATION_NORMAL:
                return "normal";
        case ORIENTATION_BOTTOM_UP:
                return "bottom-up";
        case ORIENTATION_LEFT_UP:
                return "left-up";
        case ORIENTATION_RIGHT_UP:
                return "right-up";
        default:
                g_assert_not_reached ();
        }
}

static OrientationUp
get_orientation_from_device (GUdevDevice *dev)
{
        const char *value;

        value = g_udev_device_get_property (dev, "ID_INPUT_ACCELEROMETER_ORIENTATION");
        if (value == NULL) {
                g_debug ("Couldn't find orientation for accelerometer %s",
                         g_udev_device_get_sysfs_path (dev));
                return ORIENTATION_UNDEFINED;
        }
        g_debug ("Found orientation '%s' for accelerometer %s",
                 value, g_udev_device_get_sysfs_path (dev));

        return orientation_from_string (value);
}

static void
on_xrandr_action_call_finished (GObject      *source_object,
                                GAsyncResult *res,
                                gpointer      user_data)
{
        g_autoptr(GTask) request = user_data;
        CsdOrientationManager *manager = g_task_get_source_object (request);
        g_autoptr(GError) error = NULL;
        g_autoptr(GVariant) result = g_dbus_proxy_call_finish (G_DBUS_PROXY (source_object), res, &error);

        if (g_task_get_cancellable (request) != manager->priv->cancellable)
                return;

        g_clear_object (&manager->priv->cancellable);
        if (error != NULL && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                g_warning ("Unable to call 'RotateTo': %s", error->message);
}

static void
do_xrandr_action (CsdOrientationManager *manager,
                  Rotation        rotation)
{
        CsdOrientationManagerPrivate *priv = manager->priv;
        GTimeVal tv;
        gint64 timestamp;

        if (priv->connection == NULL || priv->xrandr_proxy == NULL) {
                g_warning ("No existing D-Bus connection trying to handle XRANDR keys");
                return;
        }

        if (priv->cancellable != NULL) {
                g_debug ("xrandr action already in flight");
                return;
        }

        g_get_current_time (&tv);
        timestamp = tv.tv_sec * 1000 + tv.tv_usec / 1000;

        priv->cancellable = g_cancellable_new ();

        g_dbus_proxy_call (priv->xrandr_proxy,
                           "RotateTo",
                           g_variant_new ("(ix)", rotation, timestamp),
                           G_DBUS_CALL_FLAGS_NONE,
                           -1,
                           priv->cancellable,
                           on_xrandr_action_call_finished,
                           g_task_new (manager, priv->cancellable, NULL, NULL));
}

static void
do_rotation (CsdOrientationManager *manager)
{
        Rotation rotation;

        if (manager->priv->orientation_lock) {
                g_debug ("Orientation changed, but we are locked");
                return;
        }
        if (manager->priv->prev_orientation == ORIENTATION_UNDEFINED) {
                g_debug ("Not trying to rotate, orientation is undefined");
                return;
        }

        rotation = orientation_to_rotation (manager->priv->prev_orientation);

        do_xrandr_action (manager, rotation);
}

static void
client_uevent_cb (GUdevClient           *client,
                  gchar                 *action,
                  GUdevDevice           *device,
                  CsdOrientationManager *manager)
{
        const char *sysfs_path;
        OrientationUp orientation;

        sysfs_path = g_udev_device_get_sysfs_path (device);
        g_debug ("Received uevent '%s' from '%s'", action, sysfs_path);

        if (manager->priv->orientation_lock)
                return;

        if (g_str_equal (action, "change") == FALSE)
                return;

        if (g_strcmp0 (manager->priv->sysfs_path, sysfs_path) != 0)
                return;

        g_debug ("Received an event from the accelerometer");

        orientation = get_orientation_from_device (device);
        if (orientation != manager->priv->prev_orientation) {
                manager->priv->prev_orientation = orientation;
                g_debug ("Orientation changed to '%s', switching screen rotation",
                         orientation_to_string (manager->priv->prev_orientation));

                do_rotation (manager);
        }
}

static void
orientation_lock_changed_cb (GSettings             *settings,
                             gchar                 *key,
                             CsdOrientationManager *manager)
{
        gboolean new;

        new = g_settings_get_boolean (settings, key);
        if (new == manager->priv->orientation_lock)
                return;

        manager->priv->orientation_lock = new;

        if (new == FALSE) {
                if (manager->priv->mpu_accel_x != NULL && manager->priv->mpu_timer_id == 0)
                        manager->priv->mpu_timer_id = g_timeout_add_seconds (
                                MPU_POLL_INTERVAL, (GSourceFunc) mpu_timer, manager);
                /* Handle the rotations that could have occurred while
                 * we were locked */
                do_rotation (manager);
        }
}

static void
xrandr_ready_cb (GObject *source_object, GAsyncResult *res, gpointer user_data)
{
        g_autoptr(GTask) request = user_data;
        CsdOrientationManager *manager = g_task_get_source_object (request);
        g_autoptr(GError) error = NULL;
        g_autoptr(GDBusProxy) proxy = g_dbus_proxy_new_finish (res, &error);

        if (g_task_get_cancellable (request) != manager->priv->startup)
                return;

        if (proxy == NULL) {
                g_warning ("Failed to get proxy for XRandR operations: %s", error->message);
                return;
        }

        manager->priv->xrandr_proxy = g_steal_pointer (&proxy);
}

static void
on_bus_gotten (GObject *source_object, GAsyncResult *res, gpointer user_data)
{
        g_autoptr(GTask) request = user_data;
        CsdOrientationManager *manager = g_task_get_source_object (request);
        CsdOrientationManagerPrivate *p = manager->priv;
        g_autoptr(GError) error = NULL;
        g_autoptr(GDBusConnection) connection = g_bus_get_finish (res, &error);

        if (g_task_get_cancellable (request) != p->startup)
                return;
        if (connection == NULL) {
                g_warning ("Could not get session bus: %s", error->message);
                return;
        }

        p->connection = g_steal_pointer (&connection);
        p->registration_id = g_dbus_connection_register_object (
                p->connection, CSD_ORIENTATION_DBUS_PATH,
                p->introspection_data->interfaces[0], NULL, NULL, NULL, NULL);

        g_dbus_proxy_new (p->connection, G_DBUS_PROXY_FLAGS_NONE, NULL,
                          "org.freedesktop.SettingsDaemon",
                          "/org/freedesktop/SettingsDaemon/XRANDR",
                          "org.freedesktop.SettingsDaemon.XRANDR_2",
                          p->startup, xrandr_ready_cb,
                          g_task_new (manager, p->startup, NULL, NULL));
}

static GUdevDevice *
get_accelerometer (GUdevClient *client)
{
        GList *list, *listiio, *l;
        GUdevDevice *ret, *parent;

        /* Look for a device with the ID_INPUT_ACCELEROMETER=1 property */
        ret = NULL;
        list = g_udev_client_query_by_subsystem (client, "input");
        listiio = g_udev_client_query_by_subsystem (client, "iio");
        list = g_list_concat(list, listiio);
        for (l = list; l != NULL; l = l->next) {
                GUdevDevice *dev;

                dev = l->data;
                if (g_udev_device_get_property_as_boolean (dev, "ID_INPUT_ACCELEROMETER")) {
                        g_clear_object (&ret);
                        ret = dev;
                        continue;
                }
                g_object_unref (dev);
        }
        g_list_free (list);

        if (ret == NULL)
                return NULL;

        /* Now walk up to the parent */
        parent = g_udev_device_get_parent (ret);
        if (parent == NULL)
                return ret;

        if (g_udev_device_get_property_as_boolean (parent, "ID_INPUT_ACCELEROMETER")) {
                g_object_unref (ret);
                ret = parent;
        } else {
                g_object_unref (parent);
        }

        return ret;
}

static int
read_sysfs_attr_as_int (const char *filename)
{
        char buf[40] = {0};
        int value = 0;
        int fd = open (filename, O_RDONLY);
        if (fd < 0)
                return 0;

        ssize_t bytes_read = read (fd, buf, sizeof buf - 1);
        close (fd);
        if (bytes_read > 0)
                sscanf (buf, "%d", &value);
        return value;
}

static gboolean
mpu_timer (CsdOrientationManager *manager)
{
        CsdOrientationManagerPrivate *p = manager->priv;
        OrientationUp orientation = p->prev_orientation;

        if (p->xrandr_proxy == NULL)
                return G_SOURCE_CONTINUE;

        int x = read_sysfs_attr_as_int (p->mpu_accel_x);
        int y = read_sysfs_attr_as_int (p->mpu_accel_y);
        if (x > MPU_THRESHOLD)
                orientation = ORIENTATION_NORMAL;
        if (x < -MPU_THRESHOLD)
                orientation = ORIENTATION_BOTTOM_UP;
        if (y > MPU_THRESHOLD)
                orientation = ORIENTATION_RIGHT_UP;
        if (y < -MPU_THRESHOLD)
                orientation = ORIENTATION_LEFT_UP;

        if (orientation != p->prev_orientation || p->mpu_first_read) {
                p->mpu_first_read = FALSE;
                p->prev_orientation = orientation;
                do_rotation (manager);
        }

        if (!p->orientation_lock)
                return G_SOURCE_CONTINUE;

        p->mpu_timer_id = 0;
        return G_SOURCE_REMOVE;
}

static gboolean
csd_orientation_manager_idle_cb (CsdOrientationManager *manager)
{
        const char * const subsystems[] = { "input", NULL };
        GUdevDevice *dev;

        manager->priv->start_idle_id = 0;
        manager->priv->settings = g_settings_new (CONF_SCHEMA);
        manager->priv->orientation_lock = g_settings_get_boolean (manager->priv->settings, ORIENTATION_LOCK_KEY);
        g_signal_connect (G_OBJECT (manager->priv->settings), "changed::orientation-lock",
                          G_CALLBACK (orientation_lock_changed_cb), manager);

        manager->priv->client = g_udev_client_new (subsystems);
        dev = get_accelerometer (manager->priv->client);
        if (dev == NULL) {
                g_debug ("Did not find an accelerometer");
                return FALSE;
        }
        manager->priv->sysfs_path = g_strdup (g_udev_device_get_sysfs_path (dev));
        g_debug ("Found accelerometer at sysfs path '%s'", manager->priv->sysfs_path);

        manager->priv->prev_orientation = get_orientation_from_device (dev);

        /* Poll the sysfs attributes exposed by MPU6050 as it is not an uevent based input driver */
        if (g_strcmp0 (g_udev_device_get_sysfs_attr (dev, "name"), "mpu6050") == 0) {
                manager->priv->prev_orientation = ORIENTATION_NORMAL;
                manager->priv->mpu_accel_x = g_build_filename (manager->priv->sysfs_path, "in_accel_x_raw", NULL);
                manager->priv->mpu_accel_y = g_build_filename (manager->priv->sysfs_path, "in_accel_y_raw", NULL);
                manager->priv->mpu_first_read = TRUE;
                manager->priv->mpu_timer_id = g_timeout_add_seconds (
                        MPU_POLL_INTERVAL, (GSourceFunc) mpu_timer, manager);
        }

        g_object_unref (dev);

        /* Start process of owning a D-Bus name */
        g_bus_get (G_BUS_TYPE_SESSION,
                   manager->priv->startup, on_bus_gotten,
                   g_task_new (manager, manager->priv->startup, NULL, NULL));

        g_signal_connect (G_OBJECT (manager->priv->client), "uevent",
                          G_CALLBACK (client_uevent_cb), manager);


        return FALSE;
}

gboolean
csd_orientation_manager_start (CsdOrientationManager *manager,
                         GError         **error)
{

        if (manager->priv->startup != NULL)
                return TRUE;

        manager->priv->startup = g_cancellable_new ();
        manager->priv->start_idle_id = g_idle_add ((GSourceFunc) csd_orientation_manager_idle_cb, manager);

        manager->priv->introspection_data = g_dbus_node_info_new_for_xml (introspection_xml, NULL);
        g_assert (manager->priv->introspection_data != NULL);


        return TRUE;
}

void
csd_orientation_manager_stop (CsdOrientationManager *manager)
{
        CsdOrientationManagerPrivate *p = manager->priv;

        g_debug ("Stopping orientation manager");

        g_clear_handle_id (&p->start_idle_id, g_source_remove);
        g_clear_handle_id (&p->mpu_timer_id, g_source_remove);
        if (p->startup != NULL)
                g_cancellable_cancel (p->startup);
        if (p->cancellable != NULL)
                g_cancellable_cancel (p->cancellable);
        g_clear_object (&p->startup);
        g_clear_object (&p->cancellable);

        if (p->registration_id != 0) {
                g_dbus_connection_unregister_object (p->connection, p->registration_id);
                p->registration_id = 0;
        }

        g_clear_object (&p->settings);
        g_clear_object (&p->client);
        g_clear_object (&p->xrandr_proxy);
        g_clear_object (&p->connection);
        g_clear_pointer (&p->sysfs_path, g_free);
        g_clear_pointer (&p->mpu_accel_x, g_free);
        g_clear_pointer (&p->mpu_accel_y, g_free);
        g_clear_pointer (&p->introspection_data, g_dbus_node_info_unref);
        p->prev_orientation = ORIENTATION_UNDEFINED;
}

static void
csd_orientation_manager_finalize (GObject *object)
{
        CsdOrientationManager *orientation_manager;

        g_return_if_fail (object != NULL);
        g_return_if_fail (CSD_IS_ORIENTATION_MANAGER (object));

        orientation_manager = CSD_ORIENTATION_MANAGER (object);

        g_return_if_fail (orientation_manager->priv != NULL);

        csd_orientation_manager_stop (orientation_manager);

        G_OBJECT_CLASS (csd_orientation_manager_parent_class)->finalize (object);
}

CsdOrientationManager *
csd_orientation_manager_new (void)
{
        if (manager_object != NULL) {
                g_object_ref (manager_object);
        } else {
                manager_object = g_object_new (CSD_TYPE_ORIENTATION_MANAGER, NULL);
                g_object_add_weak_pointer (manager_object,
                                           (gpointer *) &manager_object);
        }

        return CSD_ORIENTATION_MANAGER (manager_object);
}
