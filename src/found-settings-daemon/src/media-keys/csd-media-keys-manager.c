/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2001-2003 Bastien Nocera <hadess@hadess.net>
 * Copyright (C) 2006-2007 William Jon McCann <mccann@jhu.edu>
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

#include <sys/types.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <math.h>

#include <locale.h>

#include <glib.h>
#include <glib/gi18n.h>
#include <gio/gio.h>
#include <gdk/gdk.h>
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#include <gio/gdesktopappinfo.h>
#include <gio/gunixfdlist.h>

#ifdef HAVE_GUDEV
#include <gudev/gudev.h>
#endif

#include "mpris-controller.h"
#include "csd-media-keys-manager.h"

#include "csd-osd-window.h"

#include "csd-power-helper.h"
#include "csd-input-helper.h"
#include "csd-enums.h"

#include <canberra.h>
#include <pulse/pulseaudio.h>
#include "gvc-mixer-control.h"

#include "media-key-bindings.h"
#include "csd-desktop.h"


/* For media keys, we need to keep using org.gnome because
   that's what apps are looking for */
#define GNOME_DBUS_PATH "/org/freedesktop/SettingsDaemon"
#define GNOME_DBUS_NAME "org.freedesktop.SettingsDaemon"
#define CSD_MEDIA_KEYS_DBUS_PATH GNOME_DBUS_PATH "/MediaKeys"
#define CSD_MEDIA_KEYS_DBUS_NAME GNOME_DBUS_NAME ".MediaKeys"



#define GNOME_SESSION_DBUS_NAME "org.gnome.SessionManager"
#define GNOME_SESSION_DBUS_PATH "/org/gnome/SessionManager"
#define GNOME_SESSION_DBUS_INTERFACE "org.gnome.SessionManager"

#define GNOME_KEYRING_DBUS_NAME "org.gnome.keyring"
#define GNOME_KEYRING_DBUS_PATH "/org/gnome/keyring/daemon"
#define GNOME_KEYRING_DBUS_INTERFACE "org.gnome.keyring.Daemon"

static const gchar introspection_xml[] =
"<node>  <interface name='org.freedesktop.SettingsDaemon.MediaKeys'>       <method name='VolumeStepDown'>         <arg name='volume' type='i' direction='out' />       </method>       <method name='VolumeStepUp'>         <arg name='volume' type='i' direction='out' />       </method>       <method name='GetMediaKeysList'>         <arg name='list' type='as' direction='out' />       </method>       <method name='ActivateActionByKey'>         <arg name='key' type='s' direction='in' />         <arg name='value' type='v' direction='in' />         <arg name='result' type='b' direction='out' />       </method>       <method name='ShowOSDWindow'>         <arg name='icon_name' type='s' direction='in' />         <arg name='show_level' type='b' direction='in' />         <arg name='level' type='i' direction='in' />         <arg name='result' type='b' direction='out' />       </method>  </interface>"
"</node>";

#define SETTINGS_INTERFACE_DIR "org.cdos.desktop.interface"
#define SETTINGS_POWER_DIR "org.cdos.settings-daemon.plugins.power"
#define SETTINGS_XSETTINGS_DIR "org.cdos.settings-daemon.plugins.xsettings"
#define SETTINGS_TOUCHPAD_DIR "org.cdos.settings-daemon.peripherals.touchpad"
#define TOUCHPAD_ENABLED_KEY "touchpad-enabled"
#define HIGH_CONTRAST "HighContrast"

#define VOLUME_STEP 5           /* percents for one volume button press */
#define MAX_VOLUME 65536.0

#define SYSTEMD_DBUS_NAME                       "org.freedesktop.login1"
#define SYSTEMD_DBUS_PATH                       "/org/freedesktop/login1"
#define SYSTEMD_DBUS_INTERFACE                  "org.freedesktop.login1.Manager"

#define CSD_MEDIA_KEYS_MANAGER_GET_PRIVATE(o) (G_TYPE_INSTANCE_GET_PRIVATE ((o), CSD_TYPE_MEDIA_KEYS_MANAGER, CsdMediaKeysManagerPrivate))

typedef struct {
        char   *application;
        char   *name;
        guint32 time;
        guint   watch_id;
} MediaPlayer;

struct CsdMediaKeysManagerPrivate
{
        /* Volume bits */
        GvcMixerControl *volume;
        GvcMixerStream  *stream;
        ca_context      *ca;

#ifdef HAVE_GUDEV
        GHashTable      *streams; /* key = input device node, value = stream id */
        GUdevClient     *udev_client;
#endif /* HAVE_GUDEV */

        GtkWidget       *dialog;

        /* HighContrast theme settings */
        GSettings       *interface_settings;
        char            *icon_theme;
        char            *gtk_theme;

        /* Power stuff */
        GSettings       *power_settings;
        GDBusProxy      *upower_proxy;
        GDBusProxy      *power_screen_proxy;
        GDBusProxy      *power_keyboard_proxy;
        GDBusProxy      *power_mode_proxy;
        gboolean         power_mode_enabled;

        /* systemd stuff */
        GDBusProxy      *logind_proxy;
        gint             inhibit_keys_fd;

        /* Multihead stuff */
        GdkScreen       *current_screen;
        GSList          *screens;
        int              opcode;

        GList           *media_players;

        GDBusNodeInfo   *introspection_data;
        GDBusConnection *connection;
        GCancellable    *bus_cancellable;
        GDBusProxy      *xrandr_proxy;
        GCancellable    *cancellable;

        guint            start_idle_id;
        guint            keyboard_watch;
        guint            media_registration;
        GSettings       *key_settings;
        GPtrArray       *custom_keys;
        GDBusProxy      *key_grabber;
        GDBusProxy      *touchpad_mode;
        GDBusProxy      *keyboard_mode;
        GDBusProxy      *vendor_power_mode;
        GDBusProxy      *vendor_brightness;
        GDBusProxy      *vendor_shortcuts;
        guint            screen_step_id;
        GDesktopMediaKeyType screen_step;
        GHashTable      *accelerators;

        MprisController *mpris_controller;

};

static void     csd_media_keys_manager_class_init  (CsdMediaKeysManagerClass *klass);
static void     csd_media_keys_manager_init        (CsdMediaKeysManager      *media_keys_manager);
static void     csd_media_keys_manager_finalize    (GObject                  *object);
static void     register_manager                   (CsdMediaKeysManager      *manager);
static gboolean do_action (CsdMediaKeysManager *manager,
                           const gchar         *devnode,
                           GDesktopMediaKeyType type,
                           gint64               timestamp);

G_DEFINE_TYPE (CsdMediaKeysManager, csd_media_keys_manager, G_TYPE_OBJECT)

static gpointer manager_object = NULL;

#define NOTIFY_CAP_PRIVATE_SYNCHRONOUS "x-canonical-private-synchronous"
#define NOTIFY_CAP_PRIVATE_ICON_ONLY "x-canonical-private-icon-only"
#define NOTIFY_HINT_TRUE "true"


static const char *volume_icons[] = {
        "notification-audio-volume-muted",
        "notification-audio-volume-low",
        "notification-audio-volume-medium",
        "notification-audio-volume-high",
        NULL
};

static const char *brightness_icons[] = {
        "notification-display-brightness-off",
	"notification-display-brightness-low",
	"notification-display-brightness-medium",
	"notification-display-brightness-high",
	"notification-display-brightness-full",
        NULL
};

static const char *kb_backlight_icons[] = {
        "notification-keyboard-brightness-off",
        "notification-keyboard-brightness-low",
        "notification-keyboard-brightness-medium",
        "notification-keyboard-brightness-high",
        "notification-keyboard-brightness-full",
        NULL
};

static const char *
calculate_icon_name (gint value, const char **icon_names)
{
        value = CLAMP (value, 0, 100);
        gint length = g_strv_length ((char **)icon_names);
        gint s = (length - 1) * value / 100 + 1;
        s = CLAMP (s, 1, length - 1);

        return icon_names[s];
}

static void
init_screens (CsdMediaKeysManager *manager)
{
        GdkDisplay *display;
        int i;

        display = gdk_display_get_default ();
        for (i = 0; i < gdk_display_get_n_screens (display); i++) {
                GdkScreen *screen;

                screen = gdk_display_get_screen (display, i);
                if (screen == NULL) {
                        continue;
                }
                manager->priv->screens = g_slist_append (manager->priv->screens, screen);
        }

        manager->priv->current_screen = manager->priv->screens->data;
}

static char *
get_term_command (CsdMediaKeysManager *manager)
{
        char *cmd_term, *cmd_args;;
        char *cmd = NULL;
        GSettings *settings;

        settings = g_settings_new ("org.cdos.desktop.default-applications.terminal");
        cmd_term = g_settings_get_string (settings, "exec");
        if (cmd_term[0] == '\0')
                cmd_term = g_strdup ("gnome-terminal");

        cmd_args = g_settings_get_string (settings, "exec-arg");
        if (strcmp (cmd_term, "") != 0) {
                cmd = g_strdup_printf ("%s %s -e", cmd_term, cmd_args);
        } else {
                cmd = g_strdup_printf ("%s -e", cmd_term);
        }

        g_free (cmd_args);
        g_free (cmd_term);
        g_object_unref (settings);

        return cmd;
}

static char **
get_keyring_env (CsdMediaKeysManager *manager)
{
	GError *error = NULL;
	GVariant *variant, *item;
	GVariantIter *iter;
	char **envp;

	variant = g_dbus_connection_call_sync (manager->priv->connection,
					       GNOME_KEYRING_DBUS_NAME,
					       GNOME_KEYRING_DBUS_PATH,
					       GNOME_KEYRING_DBUS_INTERFACE,
					       "GetEnvironment",
					       NULL,
					       NULL,
					       G_DBUS_CALL_FLAGS_NONE,
					       -1,
					       NULL,
					       &error);
	if (variant == NULL) {
		g_warning ("Failed to call GetEnvironment on keyring daemon: %s", error->message);
		g_error_free (error);
		return NULL;
	}

	envp = g_get_environ ();

	g_variant_get (variant, "(a{ss})", &iter);

	while ((item = g_variant_iter_next_value (iter))) {
		char *key;
		char *value;

		g_variant_get (item,
			       "{ss}",
			       &key,
			       &value);

		envp = g_environ_setenv (envp, key, value, TRUE);

		g_variant_unref (item);
		g_free (key);
		g_free (value);
	}

	g_variant_iter_free (iter);
	g_variant_unref (variant);

	return envp;
}

static void
execute (CsdMediaKeysManager *manager,
         char                *cmd,
         gboolean             need_term)
{
        gboolean retval;
        char   **argv;
        int      argc;
        char    *exec;
        char    *term = NULL;
        GError  *error = NULL;

        retval = FALSE;

        if (need_term)
                term = get_term_command (manager);

        if (term) {
                exec = g_strdup_printf ("%s %s", term, cmd);
                g_free (term);
        } else {
                exec = g_strdup (cmd);
        }

        if (g_shell_parse_argv (exec, &argc, &argv, NULL)) {
		char   **envp;

		envp = get_keyring_env (manager);

                retval = g_spawn_async (g_get_home_dir (),
                                        argv,
                                        envp,
                                        G_SPAWN_SEARCH_PATH,
                                        NULL,
                                        NULL,
                                        NULL,
                                        &error);

                g_strfreev (argv);
                g_strfreev (envp);
        }

        if (retval == FALSE) {
                g_warning ("Couldn't execute command: %s: %s", exec, error->message);
                g_error_free (error);
        }
        g_free (exec);
}

static void
dialog_init (CsdMediaKeysManager *manager)
{
        if (manager->priv->dialog != NULL
            && !csd_osd_window_is_valid (CSD_OSD_WINDOW (manager->priv->dialog))) {
                gtk_widget_destroy (manager->priv->dialog);
                manager->priv->dialog = NULL;
        }

        if (manager->priv->dialog == NULL) {
                manager->priv->dialog = csd_osd_window_new ();
        }
}

static void
dialog_show (CsdMediaKeysManager *manager)
{
        int            orig_w;
        int            orig_h;
        int            screen_w;
        int            screen_h;
        int            x;
        int            y;
        GdkRectangle   geometry;
        int            monitor;

        gtk_window_set_screen (GTK_WINDOW (manager->priv->dialog),
                               manager->priv->current_screen);

        /*
         * get the window size
         * if the window hasn't been mapped, it doesn't necessarily
         * know its true size, yet, so we need to jump through hoops
         */
        gtk_window_get_default_size (GTK_WINDOW (manager->priv->dialog), &orig_w, &orig_h);

        monitor = gdk_screen_get_primary_monitor (manager->priv->current_screen);

        gdk_screen_get_monitor_geometry (manager->priv->current_screen,
                                         monitor,
                                         &geometry);

        screen_w = geometry.width;
        screen_h = geometry.height;

        x = ((screen_w - orig_w) / 2) + geometry.x;
        y = geometry.y + (screen_h / 2) + (screen_h / 2 - orig_h) / 2;

        gtk_window_move (GTK_WINDOW (manager->priv->dialog), x, y);

        gtk_widget_show (manager->priv->dialog);

        gdk_display_sync (gdk_screen_get_display (manager->priv->current_screen));
}

static void
launch_app (GAppInfo *app_info,
	    gint64    timestamp)
{
	GError *error = NULL;
        GdkAppLaunchContext *launch_context;

        /* setup the launch context so the startup notification is correct */
        launch_context = gdk_display_get_app_launch_context (gdk_display_get_default ());
        gdk_app_launch_context_set_timestamp (launch_context, timestamp);

	if (!g_app_info_launch (app_info, NULL, G_APP_LAUNCH_CONTEXT (launch_context), &error)) {
		g_warning ("Could not launch '%s': %s",
			   g_app_info_get_commandline (app_info),
			   error->message);
		g_error_free (error);
	}
        g_object_unref (launch_context);
}

static void
do_url_action (CsdMediaKeysManager *manager,
               const char          *scheme,
               gint64               timestamp)
{
        GAppInfo *app_info;

        app_info = g_app_info_get_default_for_uri_scheme (scheme);
        if (app_info != NULL) {
                launch_app (app_info, timestamp);
                g_object_unref (app_info);
        } else {
                g_warning ("Could not find default application for '%s' scheme", scheme);
	}
}

static void
do_media_action (CsdMediaKeysManager *manager,
		 gint64               timestamp)
{
        GAppInfo *app_info;

        app_info = g_app_info_get_default_for_type ("audio/x-vorbis+ogg", FALSE);
        if (app_info != NULL) {
                launch_app (app_info, timestamp);
                g_object_unref (app_info);
        } else {
                g_warning ("Could not find default application for '%s' mime-type", "audio/x-vorbis+ogg");
        }
}

static void
do_terminal_action (CsdMediaKeysManager *manager)
{
        GSettings *settings;
        char *term;

        settings = g_settings_new ("org.cdos.desktop.default-applications.terminal");
        term = g_settings_get_string (settings, "exec");

        if (term)
        execute (manager, term, FALSE);

        g_free (term);
        g_object_unref (settings);
}

static void
cinnamon_session_shutdown (CsdMediaKeysManager *manager)
{
	GError *error = NULL;
	GVariant *variant;

	/* Shouldn't happen, but you never know */
	if (manager->priv->connection == NULL) {
		execute (manager, "cinnamon-session-quit --logout", FALSE);
		return;
	}

	variant = g_dbus_connection_call_sync (manager->priv->connection,
					       GNOME_SESSION_DBUS_NAME,
					       GNOME_SESSION_DBUS_PATH,
					       GNOME_SESSION_DBUS_INTERFACE,
					       "Shutdown",
					       NULL,
					       NULL,
					       G_DBUS_CALL_FLAGS_NONE,
					       -1,
					       NULL,
					       &error);
	if (variant == NULL) {
		g_warning ("Failed to call Shutdown on session manager: %s", error->message);
		g_error_free (error);
		return;
	}
	g_variant_unref (variant);
}

static void
do_logout_action (CsdMediaKeysManager *manager)
{
        execute (manager, "cinnamon-session-quit --logout", FALSE);
}

static void
do_eject_action_cb (GDrive              *drive,
                    GAsyncResult        *res,
                    CsdMediaKeysManager *manager)
{
        g_drive_eject_with_operation_finish (drive, res, NULL);
}

#define NO_SCORE 0
#define SCORE_CAN_EJECT 50
#define SCORE_HAS_MEDIA 100
static void
do_eject_action (CsdMediaKeysManager *manager)
{
        GList *drives, *l;
        GDrive *fav_drive;
        guint score;
        GVolumeMonitor *volume_monitor;

        volume_monitor = g_volume_monitor_get ();


        /* Find the best drive to eject */
        fav_drive = NULL;
        score = NO_SCORE;
        drives = g_volume_monitor_get_connected_drives (volume_monitor);
        for (l = drives; l != NULL; l = l->next) {
                GDrive *drive = l->data;

                if (g_drive_can_eject (drive) == FALSE)
                        continue;
                if (g_drive_is_media_removable (drive) == FALSE)
                        continue;
                if (score < SCORE_CAN_EJECT) {
                        fav_drive = drive;
                        score = SCORE_CAN_EJECT;
                }
                if (g_drive_has_media (drive) == FALSE)
                        continue;
                if (score < SCORE_HAS_MEDIA) {
                        fav_drive = drive;
                        score = SCORE_HAS_MEDIA;
                        break;
                }
        }

        /* Show the dialogue */
        dialog_init (manager);
        csd_osd_window_set_action_custom (CSD_OSD_WINDOW (manager->priv->dialog),
                                                 "media-eject-symbolic",
                                                 FALSE);
        dialog_show (manager);

        /* Clean up the drive selection and exit if no suitable
         * drives are found */
        if (fav_drive != NULL)
                fav_drive = g_object_ref (fav_drive);

        g_list_foreach (drives, (GFunc) g_object_unref, NULL);
        if (fav_drive == NULL)
                return;

        /* Eject! */
        g_drive_eject_with_operation (fav_drive, G_MOUNT_UNMOUNT_FORCE,
                                      NULL, NULL,
                                      (GAsyncReadyCallback) do_eject_action_cb,
                                      manager);
        g_object_unref (fav_drive);
        g_object_unref (volume_monitor);
}

static void
do_home_key_action (CsdMediaKeysManager *manager,
		    gint64               timestamp)
{
	GFile *file;
	GError *error = NULL;
	char *uri;

	file = g_file_new_for_path (g_get_home_dir ());
	uri = g_file_get_uri (file);
	g_object_unref (file);

	if (gtk_show_uri (NULL, uri, timestamp, &error) == FALSE) {
		g_warning ("Failed to launch '%s': %s", uri, error->message);
		g_error_free (error);
	}
	g_free (uri);
}

static void
do_execute_desktop (CsdMediaKeysManager *manager,
		    const char          *desktop,
		    gint64               timestamp)
{
        GDesktopAppInfo *app_info;

        app_info = g_desktop_app_info_new (desktop);
        if (app_info != NULL) {
                launch_app (G_APP_INFO (app_info), timestamp);
                g_object_unref (app_info);
        } else {
                g_warning ("Could not find application '%s'", desktop);
	}
}

static void
do_touchpad_osd_action (CsdMediaKeysManager *manager, gboolean state)
{
    dialog_init (manager);
    csd_osd_window_set_action_custom (CSD_OSD_WINDOW (manager->priv->dialog),
                                            state ? "input-touchpad-symbolic" : "touchpad-disabled-symbolic",
                                            FALSE);
    dialog_show (manager);
}

static void
do_touchpad_action (CsdMediaKeysManager *manager)
{
        GSettings *settings;
        gboolean state;

        if (touchpad_is_present () == FALSE) {
                do_touchpad_osd_action (manager, FALSE);
                return;
        }

        settings = g_settings_new (SETTINGS_TOUCHPAD_DIR);
        state = g_settings_get_boolean (settings, TOUCHPAD_ENABLED_KEY);

        do_touchpad_osd_action (manager, !state);

        g_settings_set_boolean (settings, TOUCHPAD_ENABLED_KEY, !state);
        g_object_unref (settings);
}

static void
update_dialog (CsdMediaKeysManager *manager,
               GvcMixerStream      *stream,
               gint                 vol,
               gboolean             muted,
               gboolean             sound_changed,
               gboolean             quiet)
{    
        vol = CLAMP (vol, 0, 100);

        dialog_init (manager);
        csd_osd_window_set_volume_muted (CSD_OSD_WINDOW (manager->priv->dialog),
                                                muted);
        csd_osd_window_set_volume_level (CSD_OSD_WINDOW (manager->priv->dialog), vol);
        csd_osd_window_set_action (CSD_OSD_WINDOW (manager->priv->dialog),
                                          CSD_OSD_WINDOW_ACTION_VOLUME);
        dialog_show (manager);

done:
        if (quiet == FALSE && sound_changed != FALSE && muted == FALSE) {                            
                GSettings *settings = g_settings_new ("org.cdos.desktop.sound");
                gboolean enabled = g_settings_get_boolean (settings, "volume-sound-enabled");
                char *sound = g_settings_get_string (settings, "volume-sound-file");                
                if (enabled) {
                    ca_context_change_device (manager->priv->ca, gvc_mixer_stream_get_name (stream));
                    ca_context_play (manager->priv->ca, 1, CA_PROP_MEDIA_FILENAME, sound, NULL);
                }
                g_free(sound);
                g_object_unref (settings);
        }
}

#ifdef HAVE_GUDEV
/* PulseAudio gives us /devices/... paths, when udev
 * expects /sys/devices/... paths. */
static GUdevDevice *
get_udev_device_for_sysfs_path (CsdMediaKeysManager *manager,
				const char *sysfs_path)
{
	char *path;
	GUdevDevice *dev;

	if (sysfs_path == NULL)
		return NULL;
	path = g_strdup_printf ("/sys%s", sysfs_path);
	dev = g_udev_client_query_by_sysfs_path (manager->priv->udev_client, path);
	g_free (path);

	return dev;
}

static GvcMixerStream *
get_stream_for_device (CsdMediaKeysManager *manager,
			  const gchar         *devnode)
{
	gpointer id_ptr;
	GvcMixerStream *res;
	GUdevDevice *dev, *parent;
	GSList *sinks, *l;

        if (devnode == NULL || *devnode == '\0')
                return NULL;
	id_ptr = g_hash_table_lookup (manager->priv->streams, devnode);
	if (id_ptr != NULL) {
		if (GPOINTER_TO_UINT (id_ptr) == (guint) -1)
			return NULL;
		else
			return gvc_mixer_control_lookup_stream_id (manager->priv->volume, GPOINTER_TO_UINT (id_ptr));
	}

	dev = g_udev_client_query_by_device_file (manager->priv->udev_client, devnode);
	if (dev == NULL)
		return NULL;

	if (g_strcmp0 (g_udev_device_get_property (dev, "ID_BUS"), "usb") != 0) {
		g_debug ("Not handling XInput device %s, not USB", devnode);
		g_hash_table_insert (manager->priv->streams,
				     g_strdup (devnode),
				     GUINT_TO_POINTER ((guint) -1));
		g_object_unref (dev);
		return NULL;
	}

	parent = g_udev_device_get_parent_with_subsystem (dev, "usb", "usb_device");
	if (parent == NULL) {
		g_warning ("No USB device parent for XInput device %s even though it's USB", devnode);
		g_object_unref (dev);
		return NULL;
	}

	res = NULL;
	sinks = gvc_mixer_control_get_sinks (manager->priv->volume);
	for (l = sinks; l; l = l->next) {
		GvcMixerStream *stream = l->data;
		const char *sysfs_path;
		GUdevDevice *sink_dev, *sink_parent;

		sysfs_path = gvc_mixer_stream_get_sysfs_path (stream);
		sink_dev = get_udev_device_for_sysfs_path (manager, sysfs_path);
		if (sink_dev == NULL)
			continue;
		sink_parent = g_udev_device_get_parent_with_subsystem (sink_dev, "usb", "usb_device");
		g_object_unref (sink_dev);
		if (sink_parent == NULL)
			continue;

		if (g_strcmp0 (g_udev_device_get_sysfs_path (sink_parent),
			       g_udev_device_get_sysfs_path (parent)) == 0) {
			res = stream;
		}
		g_object_unref (sink_parent);
		if (res != NULL)
			break;
	}

	g_object_unref (parent);
	g_object_unref (dev);
	g_slist_free (sinks);

	if (res)
		g_hash_table_insert (manager->priv->streams,
				     g_strdup (devnode),
				     GUINT_TO_POINTER (gvc_mixer_stream_get_id (res)));
	else
		g_hash_table_insert (manager->priv->streams,
				     g_strdup (devnode),
				     GUINT_TO_POINTER ((guint) -1));

	return res;
}
#endif /* HAVE_GUDEV */

static void
do_sound_action (CsdMediaKeysManager *manager,
		 const gchar         *devnode,
                 int                  type,
                 gboolean             quiet)
{
	GvcMixerStream *stream;
        gboolean old_muted, new_muted;
        guint old_vol, new_vol, norm_vol_step, osd_vol;
        gboolean sound_changed;

        /* Find the stream that corresponds to the device, if any */
#ifdef HAVE_GUDEV
        stream = get_stream_for_device (manager, devnode);
        if (stream == NULL)
#endif /* HAVE_GUDEV */
                stream = manager->priv->stream;
        if (stream == NULL)
                return;

        norm_vol_step = PA_VOLUME_NORM * VOLUME_STEP / 100;

        /* FIXME: this is racy */
        new_vol = old_vol = gvc_mixer_stream_get_volume (stream);
        new_muted = old_muted = gvc_mixer_stream_get_is_muted (stream);
        sound_changed = FALSE;

        switch (type) {
        case G_DESKTOP_MEDIA_KEY_MUTE:
                new_muted = !old_muted;
                break;
        case G_DESKTOP_MEDIA_KEY_VOLUME_DOWN:
                if (old_vol <= norm_vol_step) {
                        new_vol = 0;
                        new_muted = TRUE;
                } else {
                        new_vol = old_vol - norm_vol_step;
                }
                break;
        case G_DESKTOP_MEDIA_KEY_VOLUME_UP:
                new_muted = FALSE;
                /* When coming out of mute only increase the volume if it was 0 */
                if (!old_muted || old_vol == 0)
                        new_vol = MIN (old_vol + norm_vol_step, MAX_VOLUME);
                break;
        }

        if (old_muted != new_muted) {
                gvc_mixer_stream_change_is_muted (stream, new_muted);
                sound_changed = TRUE;
        }

        if (old_vol != new_vol) {
                if (gvc_mixer_stream_set_volume (stream, new_vol) != FALSE) {
                        gvc_mixer_stream_push_volume (stream);
                        sound_changed = TRUE;
                }
        }

        if (type == G_DESKTOP_MEDIA_KEY_VOLUME_DOWN && old_vol == 0 && old_muted)
                osd_vol = -1;
        else if (type == G_DESKTOP_MEDIA_KEY_VOLUME_UP && old_vol == PA_VOLUME_NORM && !old_muted)
                osd_vol = 101;
        else if (!new_muted)
                osd_vol = (int) (100 * (double) new_vol / PA_VOLUME_NORM);
        else
                osd_vol = 0;
        update_dialog (manager, stream, osd_vol, new_muted, sound_changed, quiet);
}

static void
update_default_sink (CsdMediaKeysManager *manager)
{
        GvcMixerStream *stream;

        stream = gvc_mixer_control_get_default_sink (manager->priv->volume);
        if (stream == manager->priv->stream)
                return;

        if (manager->priv->stream != NULL) {
                g_object_unref (manager->priv->stream);
                manager->priv->stream = NULL;
        }

        if (stream != NULL) {
                manager->priv->stream = g_object_ref (stream);
        } else {
                g_warning ("Unable to get default sink");
        }
}

static void
on_control_state_changed (GvcMixerControl     *control,
                          GvcMixerControlState new_state,
                          CsdMediaKeysManager *manager)
{
        update_default_sink (manager);
}

static void
on_control_default_sink_changed (GvcMixerControl     *control,
                                 guint                id,
                                 CsdMediaKeysManager *manager)
{
        update_default_sink (manager);
}

#ifdef HAVE_GUDEV
static gboolean
remove_stream (gpointer key,
	       gpointer value,
	       gpointer id)
{
	if (GPOINTER_TO_UINT (value) == GPOINTER_TO_UINT (id))
		return TRUE;
	return FALSE;
}
#endif /* HAVE_GUDEV */

static void
on_control_stream_removed (GvcMixerControl     *control,
                           guint                id,
                           CsdMediaKeysManager *manager)
{
        if (manager->priv->stream != NULL) {
		if (gvc_mixer_stream_get_id (manager->priv->stream) == id) {
	                g_object_unref (manager->priv->stream);
			manager->priv->stream = NULL;
		}
        }

#ifdef HAVE_GUDEV
	g_hash_table_foreach_remove (manager->priv->streams, (GHRFunc) remove_stream, GUINT_TO_POINTER (id));
#endif
}

static void
free_media_player (MediaPlayer *player)
{
        if (player->watch_id > 0) {
                g_bus_unwatch_name (player->watch_id);
                player->watch_id = 0;
        }
        g_free (player->application);
        g_free (player->name);
        g_free (player);
}

static gint
find_by_application (gconstpointer a,
                     gconstpointer b)
{
        return strcmp (((MediaPlayer *)a)->application, b);
}

static gint
find_by_name (gconstpointer a,
              gconstpointer b)
{
        return strcmp (((MediaPlayer *)a)->name, b);
}

static gint
find_by_time (gconstpointer a,
              gconstpointer b)
{
        return ((MediaPlayer *)a)->time < ((MediaPlayer *)b)->time;
}

static void
name_vanished_handler (GDBusConnection     *connection,
                       const gchar         *name,
                       CsdMediaKeysManager *manager)
{
        GList *iter;

        iter = g_list_find_custom (manager->priv->media_players,
                                   name,
                                   find_by_name);

        if (iter != NULL) {
                MediaPlayer *player;

                player = iter->data;
                g_debug ("Deregistering vanished %s (name: %s)", player->application, player->name);
                free_media_player (player);
                manager->priv->media_players = g_list_delete_link (manager->priv->media_players, iter);
        }
}

/*
 * Register a new media player. Most applications will want to call
 * this with time = GDK_CURRENT_TIME. This way, the last registered
 * player will receive media events. In some cases, applications
 * may want to register with a lower priority (usually 1), to grab
 * events only nobody is interested.
 */
static void
csd_media_keys_manager_grab_media_player_keys (CsdMediaKeysManager *manager,
                                               const char          *application,
                                               const char          *name,
                                               guint32              time)
{
        GList       *iter;
        MediaPlayer *media_player;
        guint        watch_id;

        if (time == GDK_CURRENT_TIME) {
                GTimeVal tv;

                g_get_current_time (&tv);
                time = tv.tv_sec * 1000 + tv.tv_usec / 1000;
        }

        iter = g_list_find_custom (manager->priv->media_players,
                                   application,
                                   find_by_application);

        if (iter != NULL) {
                if (((MediaPlayer *)iter->data)->time < time) {
                        MediaPlayer *player = iter->data;
                        free_media_player (player);
                        manager->priv->media_players = g_list_delete_link (manager->priv->media_players, iter);
                } else {
                        return;
                }
        }

        watch_id = g_bus_watch_name (G_BUS_TYPE_SESSION,
                                     name,
                                     G_BUS_NAME_WATCHER_FLAGS_NONE,
                                     NULL,
                                     (GBusNameVanishedCallback) name_vanished_handler,
                                     manager,
                                     NULL);

        g_debug ("Registering %s at %u", application, time);
        media_player = g_new0 (MediaPlayer, 1);
        media_player->application = g_strdup (application);
        media_player->name = g_strdup (name);
        media_player->time = time;
        media_player->watch_id = watch_id;

        manager->priv->media_players = g_list_insert_sorted (manager->priv->media_players,
                                                             media_player,
                                                             find_by_time);
}

static void
csd_media_keys_manager_release_media_player_keys (CsdMediaKeysManager *manager,
                                                  const char          *application,
                                                  const char          *name)
{
        GList *iter = NULL;

        g_return_if_fail (application != NULL || name != NULL);

        if (application != NULL) {
                iter = g_list_find_custom (manager->priv->media_players,
                                           application,
                                           find_by_application);
        }

        if (iter == NULL && name != NULL) {
                iter = g_list_find_custom (manager->priv->media_players,
                                           name,
                                           find_by_name);
        }

        if (iter != NULL) {
                MediaPlayer *player;

                player = iter->data;
                g_debug ("Deregistering %s (name: %s)", application, player->name);
                free_media_player (player);
                manager->priv->media_players = g_list_delete_link (manager->priv->media_players, iter);
        }
}

static gboolean
csd_media_player_key_pressed (CsdMediaKeysManager *manager,
                              const char          *key)
{
        const char  *application;
        gboolean     have_listeners;
        GError      *error = NULL;
        MediaPlayer *player;

        g_return_val_if_fail (key != NULL, FALSE);

        g_debug ("Media key '%s' pressed", key);

        have_listeners = (manager->priv->media_players != NULL);

        if (!have_listeners) {
                if (!mpris_controller_key (manager->priv->mpris_controller, key)) {
                /* Popup a dialog with an (/) icon */
                dialog_init (manager);
                csd_osd_window_set_action_custom (CSD_OSD_WINDOW (manager->priv->dialog),
                                                         "action-unavailable-symbolic",
                                                         FALSE);
                dialog_show (manager);
                 }
                return TRUE;
        }

        player = manager->priv->media_players->data;
        application = player->application;

        if (g_dbus_connection_emit_signal (manager->priv->connection,
                                           player->name,
                                           CSD_MEDIA_KEYS_DBUS_PATH,
                                           CSD_MEDIA_KEYS_DBUS_NAME,
                                           "MediaPlayerKeyPressed",
                                           g_variant_new ("(ss)", application ? application : "", key),
                                           &error) == FALSE) {
                g_debug ("Error emitting signal: %s", error->message);
                g_error_free (error);
        }

        return !have_listeners;
}

static void
show_shortcut_osd (CsdMediaKeysManager *manager, const gchar *icon, gboolean level, gint value)
{
        dialog_init (manager);
        CsdOsdWindow *osd = CSD_OSD_WINDOW (manager->priv->dialog);
        csd_osd_window_set_action_custom (osd, icon, level);
        if (level)
                csd_osd_window_set_volume_level (osd, CLAMP (value, 0, 100));
        dialog_show (manager);
}

static gboolean
activate_desktop_action (CsdMediaKeysManager *manager, const gchar *name, GVariant *argument)
{
        if (g_variant_is_of_type (argument, G_VARIANT_TYPE_INT32) ||
            g_variant_is_of_type (argument, G_VARIANT_TYPE ("(i)"))) {
                gint value;
                if (g_variant_is_of_type (argument, G_VARIANT_TYPE_INT32))
                        value = g_variant_get_int32 (argument);
                else
                        g_variant_get (argument, "(i)", &value);
                if (g_str_equal (name, "screen-brightness")) {
                        show_shortcut_osd (manager, "display-brightness-symbolic", TRUE, value);
                        return TRUE;
                }
                if (g_str_equal (name, "touchpad-mode")) {
                        show_shortcut_osd (manager, "touchpad-mode-switch", FALSE, 0);
                        return TRUE;
                }
                if (g_str_equal (name, "power-mode")) {
                        const gchar *icon = value == 1 ? "power-mode-performance" :
                                            value == 2 ? "power-mode-saving" : "power-mode-balance";
                        show_shortcut_osd (manager, icon, FALSE, 0);
                        return TRUE;
                }
                if (g_str_equal (name, "keyboard-backlight-mode")) {
                        const gchar *icon = value == 0 ? "keyboard-backlight-off" :
                                            value == 1 ? "keyboard-backlight-auto" :
                                            "keyboard-backlight-50-percent";
                        show_shortcut_osd (manager, icon, FALSE, 0);
                        return TRUE;
                }
        }

        const gchar *method = NULL;
        if (g_str_equal (name, "show-desktop") && g_variant_is_of_type (argument, G_VARIANT_TYPE_BOOLEAN))
                method = "ShowDesktop";
        else if (g_str_equal (name, "app-switcher") && g_variant_is_of_type (argument, G_VARIANT_TYPE ("(ib)")))
                method = "AppSwitcher";
        else if (g_variant_is_of_type (argument, G_VARIANT_TYPE_INT32)) {
                if (g_str_equal (name, "notifications"))
                        method = "Notifications";
                else if (g_str_equal (name, "switch-workspace"))
                        method = "SwitchWorkspace";
        }

        if (method == NULL)
                return FALSE;

        g_autoptr(GVariant) parameters = g_variant_is_of_type (argument, G_VARIANT_TYPE_TUPLE) ?
                g_variant_ref (argument) : g_variant_ref_sink (g_variant_new_tuple (&argument, 1));
        g_dbus_connection_call (manager->priv->connection, "org.freedesktop.Desktop",
                                "/org/freedesktop/Desktop", "org.freedesktop.Desktop", method,
                                parameters, NULL, G_DBUS_CALL_FLAGS_NONE, 2000, NULL, NULL, NULL);
        return TRUE;
}

static void
handle_method_call (GDBusConnection       *connection,
                    const gchar           *sender,
                    const gchar           *object_path,
                    const gchar           *interface_name,
                    const gchar           *method_name,
                    GVariant              *parameters,
                    GDBusMethodInvocation *invocation,
                    gpointer               user_data)
{
        CsdMediaKeysManager *manager = (CsdMediaKeysManager *) user_data;

        if (g_str_equal (method_name, "GetMediaKeysList")) {
                GVariantBuilder keys;
                g_variant_builder_init (&keys, G_VARIANT_TYPE_STRING_ARRAY);
                for (guint i = 0; i < G_N_ELEMENTS (key_bindings); i++)
                        g_variant_builder_add (&keys, "s", key_bindings[i].name);
                for (guint i = 0; i < G_N_ELEMENTS (extra_actions); i++)
                        g_variant_builder_add (&keys, "s", extra_actions[i]);
                g_dbus_method_invocation_return_value (invocation, g_variant_new ("(as)", &keys));
        } else if (g_str_equal (method_name, "ActivateActionByKey")) {
                const gchar *name;
                g_autoptr(GVariant) value = NULL;
                g_variant_get (parameters, "(&sv)", &name, &value);
                gboolean result = activate_desktop_action (manager, name, value);
                if (!result) {
                        for (guint i = 0; i < G_N_ELEMENTS (key_bindings); i++) {
                                if (g_str_equal (key_bindings[i].name, name)) {
                                        do_action (manager, NULL, key_bindings[i].action, CurrentTime);
                                        break;
                                }
                        }
                }
                g_dbus_method_invocation_return_value (invocation, g_variant_new ("(b)", result));
        } else if (g_str_equal (method_name, "ShowOSDWindow")) {
                const gchar *icon;
                gboolean level;
                gint value;
                g_variant_get (parameters, "(&sbi)", &icon, &level, &value);
                show_shortcut_osd (manager, icon, level, value);
                g_dbus_method_invocation_return_value (invocation, g_variant_new ("(b)", TRUE));
        } else if (g_str_equal (method_name, "VolumeStepDown") || g_str_equal (method_name, "VolumeStepUp")) {
                gboolean increase = g_str_equal (method_name, "VolumeStepUp");
                do_sound_action (manager, NULL, increase ? G_DESKTOP_MEDIA_KEY_VOLUME_UP :
                                                G_DESKTOP_MEDIA_KEY_VOLUME_DOWN, FALSE);
                gint volume = manager->priv->stream != NULL ?
                        (gint) round (100.0 * gvc_mixer_stream_get_volume (manager->priv->stream) / PA_VOLUME_NORM) : -1;
                g_dbus_method_invocation_return_value (invocation, g_variant_new ("(i)", volume));
        } else {
                g_dbus_method_invocation_return_error (invocation, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD,
                                                       "Unknown method %s", method_name);
        }
}

static const GDBusInterfaceVTable interface_vtable =
{
        handle_method_call,
        NULL, /* Get Property */
        NULL, /* Set Property */
};

static gboolean
do_multimedia_player_action (CsdMediaKeysManager *manager,
                             const char          *icon,
                             const char          *key)
{
        return csd_media_player_key_pressed (manager, key);
}

static void
on_xrandr_action_call_finished (GObject             *source_object,
                                GAsyncResult        *res,
                                CsdMediaKeysManager *manager)
{
        GError *error = NULL;
        GVariant *variant;
        char *action;

        action = g_object_get_data (G_OBJECT (source_object),
                                    "csd-media-keys-manager-xrandr-action");

        variant = g_dbus_proxy_call_finish (G_DBUS_PROXY (source_object), res, &error);

        g_object_unref (manager->priv->cancellable);
        manager->priv->cancellable = NULL;

        if (error != NULL) {
                g_warning ("Unable to call '%s': %s", action, error->message);
                g_error_free (error);
        } else {
                g_variant_unref (variant);
        }

        g_free (action);
}

static void
do_xrandr_action (CsdMediaKeysManager *manager,
                  const char          *action,
                  gint64               timestamp)
{
        CsdMediaKeysManagerPrivate *priv = manager->priv;

        if (priv->connection == NULL || priv->xrandr_proxy == NULL) {
                g_warning ("No existing D-Bus connection trying to handle XRANDR keys");
                return;
        }

        if (priv->cancellable != NULL) {
                g_debug ("xrandr action already in flight");
                return;
        }

        priv->cancellable = g_cancellable_new ();

        g_object_set_data (G_OBJECT (priv->xrandr_proxy),
                           "csd-media-keys-manager-xrandr-action",
                           g_strdup (action));

        g_dbus_proxy_call (priv->xrandr_proxy,
                           action,
                           g_variant_new ("(x)", timestamp),
                           G_DBUS_CALL_FLAGS_NONE,
                           -1,
                           priv->cancellable,
                           (GAsyncReadyCallback) on_xrandr_action_call_finished,
                           manager);
}

static gboolean
do_video_out_action (CsdMediaKeysManager *manager,
                     gint64               timestamp)
{
        do_xrandr_action (manager, "VideoModeSwitch", timestamp);
        return FALSE;
}

static gboolean
do_video_rotate_action (CsdMediaKeysManager *manager,
                        gint64               timestamp)
{
        do_xrandr_action (manager, "Rotate", timestamp);
        return FALSE;
}

static void
do_toggle_accessibility_key (const char *key)
{
        GSettings *settings;
        gboolean state;

        settings = g_settings_new ("org.cdos.desktop.a11y.applications");
        state = g_settings_get_boolean (settings, key);
        g_settings_set_boolean (settings, key, !state);
        g_object_unref (settings);
}

static void
do_screenreader_action (CsdMediaKeysManager *manager)
{
        do_toggle_accessibility_key ("screen-reader-enabled");
}

static void
do_on_screen_keyboard_action (CsdMediaKeysManager *manager)
{
        do_toggle_accessibility_key ("screen-keyboard-enabled");
}

static void
do_text_size_action (CsdMediaKeysManager *manager,
                     GDesktopMediaKeyType type)
{
	gdouble factor, best, distance;
	guint i;

	/* Same values used in the Seeing tab of the Universal Access panel */
	static gdouble factors[] = {
		0.75,
		1.0,
		1.25,
		1.5
	};

	/* Figure out the current DPI scaling factor */
	factor = g_settings_get_double (manager->priv->interface_settings, "text-scaling-factor");
	factor += (type == G_DESKTOP_MEDIA_KEY_INCREASE_TEXT ? 0.25 : -0.25);

	/* Try to find a matching value */
	distance = 1e6;
	best = 1.0;
	for (i = 0; i < G_N_ELEMENTS(factors); i++) {
		gdouble d;
		d = fabs (factor - factors[i]);
		if (d < distance) {
			best = factors[i];
			distance = d;
		}
	}

	if (best == 1.0)
		g_settings_reset (manager->priv->interface_settings, "text-scaling-factor");
	else
		g_settings_set_double (manager->priv->interface_settings, "text-scaling-factor", best);
}

static void
do_toggle_contrast_action (CsdMediaKeysManager *manager)
{
	gboolean high_contrast;
	char *theme;

	/* Are we using HighContrast now? */
	theme = g_settings_get_string (manager->priv->interface_settings, "gtk-theme");
	high_contrast = g_str_equal (theme, HIGH_CONTRAST);
	g_free (theme);

	if (high_contrast != FALSE) {
		if (manager->priv->gtk_theme == NULL)
			g_settings_reset (manager->priv->interface_settings, "gtk-theme");
		else
			g_settings_set (manager->priv->interface_settings, "gtk-theme", manager->priv->gtk_theme);
		g_settings_set (manager->priv->interface_settings, "icon-theme", manager->priv->icon_theme);
	} else {
		g_settings_set (manager->priv->interface_settings, "gtk-theme", HIGH_CONTRAST);
		g_settings_set (manager->priv->interface_settings, "icon-theme", HIGH_CONTRAST);
	}
}

static void
do_config_power_action (CsdMediaKeysManager *manager,
                        const gchar *config_key)
{
        CsdPowerActionType action_type;

        action_type = g_settings_get_enum (manager->priv->power_settings,
                                           config_key);
        switch (action_type) {
        case CSD_POWER_ACTION_SUSPEND:
                csd_power_suspend (manager->priv->upower_proxy);
                break;
        case CSD_POWER_ACTION_INTERACTIVE:
                cinnamon_session_shutdown (manager);
                break;
        case CSD_POWER_ACTION_SHUTDOWN:
                //FIXME: A wee bit cheating here...
                execute (manager, "dbus-send --dest=org.gnome.SessionManager /org/gnome/SessionManager org.gnome.SessionManager.RequestShutdown", FALSE);
                break;
        case CSD_POWER_ACTION_HIBERNATE:
                csd_power_hibernate (manager->priv->upower_proxy);
                break;
        case CSD_POWER_ACTION_BLANK:
                execute (manager, "cinnamon-screensaver-command --lock", FALSE);
                break;
        case CSD_POWER_ACTION_NOTHING:
                /* these actions cannot be handled by media-keys and
                 * are not used in this context */
                break;
        }
}

static void
update_screen_cb (GObject *source, GAsyncResult *result, gpointer data)
{
        CsdMediaKeysManager *manager = data;
        g_autoptr(GVariant) reply = g_dbus_proxy_call_finish (G_DBUS_PROXY (source), result, NULL);
        if (reply != NULL && g_variant_is_of_type (reply, G_VARIANT_TYPE ("(u)"))) {
                guint percentage;
                g_variant_get (reply, "(u)", &percentage);
                if (percentage <= 100 && manager->priv->connection != NULL)
                        show_shortcut_osd (manager, "display-brightness-symbolic", TRUE, percentage);
        }
        g_object_unref (manager);
}

static gboolean
screen_step_cb (gpointer data)
{
        CsdMediaKeysManager *manager = data;
        CsdMediaKeysManagerPrivate *priv = manager->priv;
        priv->screen_step_id = 0;
        if (priv->power_screen_proxy == NULL || priv->power_mode_enabled)
                return G_SOURCE_REMOVE;

        g_dbus_proxy_call (priv->power_screen_proxy,
                           priv->screen_step == G_DESKTOP_MEDIA_KEY_SCREEN_BRIGHTNESS_UP ? "StepUp" : "StepDown",
                           NULL, G_DBUS_CALL_FLAGS_NONE, 2000, priv->bus_cancellable, update_screen_cb, g_object_ref (manager));
        return G_SOURCE_REMOVE;
}

static void
do_screen_brightness_action (CsdMediaKeysManager *manager, GDesktopMediaKeyType type)
{
        CsdMediaKeysManagerPrivate *priv = manager->priv;
        if (priv->power_mode_enabled || priv->screen_step_id != 0)
                return;
        priv->screen_step = type;
        priv->screen_step_id = g_timeout_add (200, screen_step_cb, manager);
}

static void
update_keyboard_cb (GObject *source, GAsyncResult *result, gpointer data)
{
        CsdMediaKeysManager *manager = data;
        g_autoptr(GVariant) reply = g_dbus_proxy_call_finish (G_DBUS_PROXY (source), result, NULL);
        if (reply != NULL && g_variant_is_of_type (reply, G_VARIANT_TYPE ("(u)"))) {
                guint percentage;
                g_variant_get (reply, "(u)", &percentage);
                if (percentage <= 100 && manager->priv->connection != NULL)
                        show_shortcut_osd (manager, "keyboard-brightness-symbolic", TRUE, percentage);
        }
        g_object_unref (manager);
}

static void
do_keyboard_brightness_action (CsdMediaKeysManager   *manager,
                               GDesktopMediaKeyType   type)
{
        const char *cmd;

        if (manager->priv->connection == NULL ||
            manager->priv->power_keyboard_proxy == NULL) {
                g_warning ("No existing D-Bus connection trying to handle power keys");
                return;
        }

        switch (type) {
        case G_DESKTOP_MEDIA_KEY_KEYBOARD_BRIGHTNESS_UP:
                cmd = "StepUp";
                break;
        case G_DESKTOP_MEDIA_KEY_KEYBOARD_BRIGHTNESS_DOWN:
                cmd = "StepDown";
                break;
        case G_DESKTOP_MEDIA_KEY_KEYBOARD_BRIGHTNESS_TOGGLE:
                cmd = "Toggle";
                break;
        default:
                g_assert_not_reached ();
        }

        /* call into the power plugin */
        g_dbus_proxy_call (manager->priv->power_keyboard_proxy,
                           cmd,
                           NULL,
                           G_DBUS_CALL_FLAGS_NONE,
                           2000,
                           manager->priv->bus_cancellable,
                           update_keyboard_cb,
                           g_object_ref (manager));
}

static void
do_mic_mute (CsdMediaKeysManager *manager)
{
        GvcMixerStream *source = gvc_mixer_control_get_default_source (manager->priv->volume);
        if (source == NULL)
                return;
        gboolean muted = !gvc_mixer_stream_get_is_muted (source);
        gvc_mixer_stream_change_is_muted (source, muted);
        show_shortcut_osd (manager, muted ? "mic-disable-symbolic" : "mic-enable-symbolic", FALSE, 0);
}

static void
do_webcam_action (CsdMediaKeysManager *manager, GDesktopMediaKeyType type)
{
        if (!g_file_test ("/sys/class/video4linux/video0", G_FILE_TEST_EXISTS) &&
            type == G_DESKTOP_MEDIA_KEY_WEBCAM)
                return;
        g_autoptr(GSettings) privacy = g_settings_new ("org.gnome.desktop.privacy");
        if (!g_settings_has_key (privacy, "disable-camera"))
                return;
        gboolean disabled = type == G_DESKTOP_MEDIA_KEY_WEBCAM_BLOCK ||
                (type == G_DESKTOP_MEDIA_KEY_WEBCAM && !g_settings_get_boolean (privacy, "disable-camera"));
        g_settings_set_boolean (privacy, "disable-camera", disabled);
        show_shortcut_osd (manager, disabled ? "camera-photo-symbolic-disable" : "camera-photo-symbolic", FALSE, 0);
}

static void
do_power_mode_action (CsdMediaKeysManager *manager)
{
        gint mode = (g_settings_get_enum (manager->priv->power_settings, "run-mode") + 1) % 3;
        if (manager->priv->power_mode_proxy != NULL)
                g_dbus_proxy_call (manager->priv->power_mode_proxy, "SetMode", g_variant_new ("(i)", mode),
                                   G_DBUS_CALL_FLAGS_NONE, 2000, NULL, NULL, NULL);
        show_shortcut_osd (manager, mode == 1 ? "power-mode-performance" :
                          mode == 2 ? "power-mode-saving" : "power-mode-balance", FALSE, 0);
}

static void
call_desktop (CsdMediaKeysManager *manager, const gchar *method, GVariant *parameters)
{
        if (manager->priv->connection != NULL)
                g_dbus_connection_call (manager->priv->connection, "org.freedesktop.Desktop",
                                        "/org/freedesktop/Desktop", "org.freedesktop.Desktop",
                                        method, parameters, NULL, G_DBUS_CALL_FLAGS_NONE,
                                        2000, NULL, NULL, NULL);
}

static void
rfkill_mode_ready (GObject *connection, GAsyncResult *result, gpointer data)
{
        g_autoptr(GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (connection), result, NULL);
        if (reply == NULL)
                return;
        gboolean enabled;
        g_variant_get (reply, "(b)", &enabled);
        g_dbus_connection_call (G_DBUS_CONNECTION (connection), "org.freedesktop.SettingsDaemon",
                "/org/freedesktop/SettingsDaemon/Rfkill", "org.freedesktop.SettingsDaemon.Rfkill",
                "SetAirplaneMode", g_variant_new ("(b)", !enabled), NULL,
                G_DBUS_CALL_FLAGS_NONE, 2000, NULL, NULL, NULL);
}

static void
do_rfkill_action (CsdMediaKeysManager *manager)
{
        if (manager->priv->connection != NULL)
                g_dbus_connection_call (manager->priv->connection, "org.freedesktop.SettingsDaemon",
                        "/org/freedesktop/SettingsDaemon/Rfkill", "org.freedesktop.SettingsDaemon.Rfkill",
                        "GetAirplaneMode", NULL, G_VARIANT_TYPE ("(b)"),
                        G_DBUS_CALL_FLAGS_NONE, 2000, NULL, rfkill_mode_ready, NULL);
}

static gboolean
do_action (CsdMediaKeysManager *manager,
           const gchar         *devnode,
           GDesktopMediaKeyType type,
           gint64               timestamp)
{
        char *cmd;

        g_debug ("Launching action for key type '%d' (on device node %s)", type, devnode ? devnode : "");

        switch (type) {
        case G_DESKTOP_MEDIA_KEY_TOUCHPAD:
                do_touchpad_action (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_TOUCHPAD_ON:
                do_touchpad_osd_action (manager, TRUE);
                break;
        case G_DESKTOP_MEDIA_KEY_TOUCHPAD_OFF:
                do_touchpad_osd_action (manager, FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_MUTE:
        case G_DESKTOP_MEDIA_KEY_VOLUME_DOWN:
        case G_DESKTOP_MEDIA_KEY_VOLUME_UP:
                do_sound_action (manager, devnode, type, FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_MUTE_QUIET:
                do_sound_action (manager, devnode, G_DESKTOP_MEDIA_KEY_MUTE, TRUE);
                break;
        case G_DESKTOP_MEDIA_KEY_VOLUME_DOWN_QUIET:
                do_sound_action (manager, devnode, G_DESKTOP_MEDIA_KEY_VOLUME_DOWN, TRUE);
                break;
        case G_DESKTOP_MEDIA_KEY_VOLUME_UP_QUIET:
                do_sound_action (manager, devnode, G_DESKTOP_MEDIA_KEY_VOLUME_UP, TRUE);
                break;
        case G_DESKTOP_MEDIA_KEY_LOGOUT:
                do_logout_action (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_EJECT:
                do_eject_action (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_HOME:
                do_home_key_action (manager, timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_SEARCH:
                cmd = NULL;
                if ((cmd = g_find_program_in_path ("tracker-search-tool")))
                        do_execute_desktop (manager, "tracker-needle.desktop", timestamp);
                else
                        do_execute_desktop (manager, "gnome-search-tool.desktop", timestamp);
                g_free (cmd);
                break;
        case G_DESKTOP_MEDIA_KEY_EMAIL:
                do_url_action (manager, "mailto", timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_SCREENSAVER:
                execute (manager, "cinnamon-screensaver-command --lock", FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_HELP:
                do_url_action (manager, "ghelp", timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_SCREENSHOT:
                execute (manager, "gnome-screenshot", FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_WINDOW_SCREENSHOT:
                execute (manager, "gnome-screenshot --window", FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_AREA_SCREENSHOT:
                execute (manager, "gnome-screenshot --area", FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_SCREENSHOT_CLIP:
                execute (manager, "gnome-screenshot --clipboard", FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_WINDOW_SCREENSHOT_CLIP:
                execute (manager, "gnome-screenshot --window --clipboard", FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_AREA_SCREENSHOT_CLIP:
                execute (manager, "gnome-screenshot --area --clipboard", FALSE);
                break;
        case G_DESKTOP_MEDIA_KEY_TERMINAL:
                do_terminal_action (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_WWW:
                do_url_action (manager, "http", timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_MEDIA:
                do_media_action (manager, timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_CALCULATOR:
                if ((cmd = g_find_program_in_path ("gnome-calculator"))) {
                execute (manager, "gnome-calculator", FALSE);
                } else if ((cmd = g_find_program_in_path ("galculator"))) {
                execute (manager, "galculator", FALSE);
                } else {
                execute (manager, "mate-calc", FALSE);
                }

                g_free (cmd);
                break;
        case G_DESKTOP_MEDIA_KEY_PLAY:
                return do_multimedia_player_action (manager, NULL, "Play");
        case G_DESKTOP_MEDIA_KEY_PAUSE:
                return do_multimedia_player_action (manager, NULL, "Pause");
        case G_DESKTOP_MEDIA_KEY_STOP:
                return do_multimedia_player_action (manager, NULL, "Stop");
        case G_DESKTOP_MEDIA_KEY_PREVIOUS:
                return do_multimedia_player_action (manager, NULL, "Previous");
        case G_DESKTOP_MEDIA_KEY_NEXT:
                return do_multimedia_player_action (manager, NULL, "Next");
        case G_DESKTOP_MEDIA_KEY_REWIND:
                return do_multimedia_player_action (manager, NULL, "Rewind");
        case G_DESKTOP_MEDIA_KEY_FORWARD:
                return do_multimedia_player_action (manager, NULL, "FastForward");
        case G_DESKTOP_MEDIA_KEY_REPEAT:
                return do_multimedia_player_action (manager, NULL, "Repeat");
        case G_DESKTOP_MEDIA_KEY_RANDOM:
                return do_multimedia_player_action (manager, NULL, "Shuffle");
        case G_DESKTOP_MEDIA_KEY_VIDEO_OUT:
                do_video_out_action (manager, timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_ROTATE_VIDEO:
                do_video_rotate_action (manager, timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_SCREENREADER:
                do_screenreader_action (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_ON_SCREEN_KEYBOARD:
                do_on_screen_keyboard_action (manager);
                break;
	case G_DESKTOP_MEDIA_KEY_INCREASE_TEXT:
	case G_DESKTOP_MEDIA_KEY_DECREASE_TEXT:
		do_text_size_action (manager, type);
		break;
	case G_DESKTOP_MEDIA_KEY_TOGGLE_CONTRAST:
		do_toggle_contrast_action (manager);
		break;
        case G_DESKTOP_MEDIA_KEY_SHUTDOWN:
                do_config_power_action (manager, "button-power");
                break;
        case G_DESKTOP_MEDIA_KEY_SLEEP:
                do_config_power_action (manager, "button-sleep");
                break;
        case G_DESKTOP_MEDIA_KEY_SUSPEND:
                do_config_power_action (manager, "button-suspend");
                break;
        case G_DESKTOP_MEDIA_KEY_HIBERNATE:
                do_config_power_action (manager, "button-hibernate");
                break;
        case G_DESKTOP_MEDIA_KEY_SCREEN_BRIGHTNESS_UP:
        case G_DESKTOP_MEDIA_KEY_SCREEN_BRIGHTNESS_DOWN:
                do_screen_brightness_action (manager, type);
                break;
        case G_DESKTOP_MEDIA_KEY_KEYBOARD_BRIGHTNESS_UP:
        case G_DESKTOP_MEDIA_KEY_KEYBOARD_BRIGHTNESS_DOWN:
        case G_DESKTOP_MEDIA_KEY_KEYBOARD_BRIGHTNESS_TOGGLE:
                do_keyboard_brightness_action (manager, type);
                break;
        case G_DESKTOP_MEDIA_KEY_BATTERY:
                do_execute_desktop (manager, "gnome-power-statistics.desktop", timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_MIC_MUTE:
                do_mic_mute (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_WEBCAM:
        case G_DESKTOP_MEDIA_KEY_WEBCAM_BLOCK:
        case G_DESKTOP_MEDIA_KEY_WEBCAM_UNBLOCK:
                do_webcam_action (manager, type);
                break;
        case G_DESKTOP_MEDIA_KEY_RFKILL:
                do_rfkill_action (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_POWERMODE_CHANGED:
                do_power_mode_action (manager);
                break;
        case G_DESKTOP_MEDIA_KEY_COMPUTER:
                g_spawn_command_line_async ("nemo computer:///", NULL);
                break;
        case G_DESKTOP_MEDIA_KEY_SYSTEM_MONITOR:
                do_execute_desktop (manager, "gnome-system-monitor.desktop", timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_DEVICE_MANAGER:
                do_execute_desktop (manager, "vos-devicemanager.desktop", timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_KEY_AI:
                if (g_file_test ("/usr/bin/aiassistant", G_FILE_TEST_IS_EXECUTABLE))
                        g_spawn_command_line_async ("/usr/bin/aiassistant", NULL);
                break;
        case G_DESKTOP_MEDIA_KEY_FN_ON:
        case G_DESKTOP_MEDIA_KEY_FN_OFF:
                show_shortcut_osd (manager, type == G_DESKTOP_MEDIA_KEY_FN_ON ?
                                   "fn-on-symbolic" : "fn-off-symbolic", FALSE, 0);
                break;
        case G_DESKTOP_MEDIA_KEY_SHOW_NOTIFICATIONS:
                call_desktop (manager, "Notifications", g_variant_new ("(i)", 1));
                show_shortcut_osd (manager, "notifications-symbolic", FALSE, 0);
                break;
        case G_DESKTOP_MEDIA_KEY_SETUP:
                do_execute_desktop (manager, "found-control-center.desktop", timestamp);
                break;
        case G_DESKTOP_MEDIA_KEY_DESKTOP_PANEL_TOGGLE:
                call_desktop (manager, "PanelToggle", NULL);
                break;
        case G_DESKTOP_MEDIA_KEY_CYCLE_WINDOWS:
                call_desktop (manager, "OverviewToggle", NULL);
                break;
        case G_DESKTOP_MEDIA_KEY_MAGNIFIER:
        case G_DESKTOP_MEDIA_KEY_MAGNIFIER_ZOOM_IN:
        case G_DESKTOP_MEDIA_KEY_MAGNIFIER_ZOOM_OUT:
                break;
        /* Keep the action list exhaustive. */
        case G_DESKTOP_MEDIA_KEY_SEPARATOR:
                g_assert_not_reached ();
        }

        return FALSE;
}

static void
update_theme_settings (GSettings           *settings,
		       const char          *key,
		       CsdMediaKeysManager *manager)
{
	char *theme;

	theme = g_settings_get_string (manager->priv->interface_settings, key);
	if (g_str_equal (theme, HIGH_CONTRAST)) {
		g_free (theme);
	} else {
		if (g_str_equal (key, "gtk-theme")) {
			g_free (manager->priv->gtk_theme);
			manager->priv->gtk_theme = theme;
		} else {
			g_free (manager->priv->icon_theme);
			manager->priv->icon_theme = theme;
		}
	}
}

#define KEYBINDINGS_SCHEMA "org.cdos.settings-daemon.plugins.media-keys"
#define CUSTOM_KEY_SCHEMA KEYBINDINGS_SCHEMA ".custom-keybinding"

typedef struct {
        gchar *command;
        GDesktopMediaKeyType action;
} RegisteredAction;

static void
registered_action_free (gpointer data)
{
        RegisteredAction *action = data;

        if (action != NULL) {
                g_free (action->command);
                g_free (action);
        }
}

static void
unregister_accelerators (CsdMediaKeysManager *manager)
{
        CsdMediaKeysManagerPrivate *priv = manager->priv;

        if (priv->accelerators == NULL || g_hash_table_size (priv->accelerators) == 0)
                return;

        g_autofree gchar *owner = g_dbus_proxy_get_name_owner (priv->key_grabber);
        if (owner != NULL) {
                GVariantBuilder ids;
                GHashTableIter iter;
                gpointer key;

                g_variant_builder_init (&ids, G_VARIANT_TYPE ("au"));
                g_hash_table_iter_init (&iter, priv->accelerators);
                while (g_hash_table_iter_next (&iter, &key, NULL))
                        g_variant_builder_add (&ids, "u", GPOINTER_TO_UINT (key));
                g_autoptr(GVariant) reply = g_dbus_proxy_call_sync (priv->key_grabber,
                        "UngrabAccelerators", g_variant_new ("(au)", &ids),
                        G_DBUS_CALL_FLAGS_NONE, 2000, NULL, NULL);
        }
        g_hash_table_remove_all (priv->accelerators);
}

static void
add_binding (GVariantBuilder *requested, GPtrArray *actions, const gchar *binding,
             guint modes, guint flags, GDesktopMediaKeyType type, const gchar *command)
{
        if (binding != NULL && binding[0] != '\0' && !g_str_equal (binding, "disabled")) {
                RegisteredAction *action = g_new0 (RegisteredAction, 1);
                action->action = type;
                action->command = g_strdup (command);
                g_variant_builder_add (requested, "(suu)", binding, modes, flags);
                g_ptr_array_add (actions, action);
        }
}

static void refresh_accelerators (CsdMediaKeysManager *manager);

static void
bindings_changed (GSettings *settings, const gchar *key, gpointer data)
{
        refresh_accelerators (data);
}

static void
refresh_accelerators (CsdMediaKeysManager *manager)
{
        CsdMediaKeysManagerPrivate *priv = manager->priv;
        if (priv->key_grabber == NULL)
                return;

        g_autofree gchar *owner = g_dbus_proxy_get_name_owner (priv->key_grabber);
        if (owner == NULL) {
                g_hash_table_remove_all (priv->accelerators);
                return;
        }

        unregister_accelerators (manager);
        GVariantBuilder requested;
        g_autoptr(GSettingsSchema) schema = NULL;
        g_autoptr(GPtrArray) actions = g_ptr_array_new_with_free_func (registered_action_free);
        g_variant_builder_init (&requested, G_VARIANT_TYPE ("a(suu)"));
        g_object_get (priv->key_settings, "settings-schema", &schema, NULL);

        for (guint i = 0; i < G_N_ELEMENTS (key_bindings); i++) {
                const MediaKeyBinding *key = &key_bindings[i];
                if (g_settings_schema_has_key (schema, key->name)) {
                        g_auto(GStrv) bindings = g_settings_get_strv (priv->key_settings, key->name);
                        for (guint j = 0; bindings[j] != NULL; j++)
                                add_binding (&requested, actions, bindings[j], key->modes, key->flags, key->action, NULL);
                }
                add_binding (&requested, actions, key->fallback, key->modes, key->flags, key->action, NULL);
        }

        g_ptr_array_set_size (priv->custom_keys, 0);
        g_auto(GStrv) custom_paths = g_settings_get_strv (priv->key_settings, "custom-keybindings");
        for (guint i = 0; custom_paths[i] != NULL; i++) {
                const gchar *path = custom_paths[i];
                if (!g_variant_is_object_path (path) && !(g_str_has_prefix (path, "/") && g_str_has_suffix (path, "/")))
                        continue;
                GSettings *settings = g_settings_new_with_path (CUSTOM_KEY_SCHEMA, path);
                g_autofree gchar *binding = g_settings_get_string (settings, "binding");
                g_autofree gchar *command = g_settings_get_string (settings, "command");

                g_signal_connect (settings, "changed", G_CALLBACK (bindings_changed), manager);
                g_ptr_array_add (priv->custom_keys, settings);
                if (command[0] != '\0')
                        add_binding (&requested, actions, binding, 3, 16, G_DESKTOP_MEDIA_KEY_SEPARATOR, command);
        }

        g_autoptr(GVariant) reply = g_dbus_proxy_call_sync (priv->key_grabber, "GrabAccelerators",
                g_variant_new ("(a(suu))", &requested), G_DBUS_CALL_FLAGS_NONE, 2000, NULL, NULL);
        if (reply == NULL || !g_variant_is_of_type (reply, G_VARIANT_TYPE ("(au)")))
                return;

        g_autoptr(GVariant) ids = g_variant_get_child_value (reply, 0);
        if (g_variant_n_children (ids) != actions->len)
                return;
        for (guint i = 0; i < actions->len; i++) {
                guint id;
                g_variant_get_child (ids, i, "u", &id);
                if (id != 0) {
                        g_hash_table_insert (priv->accelerators, GUINT_TO_POINTER (id), actions->pdata[i]);
                        actions->pdata[i] = NULL;
                }
        }
}

static void
keyboard_signal (GDBusProxy *proxy, gchar *sender, gchar *signal, GVariant *parameters, gpointer data)
{
        CsdMediaKeysManager *manager = data;
        guint id, timestamp;
        const gchar *device;
        if (!g_str_equal (signal, "AcceleratorActivated") ||
            !g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(uus)")))
                return;

        g_variant_get (parameters, "(uu&s)", &id, &timestamp, &device);
        RegisteredAction *action = g_hash_table_lookup (manager->priv->accelerators, GUINT_TO_POINTER (id));
        if (action == NULL)
                return;

        if (action->command != NULL) {
                g_spawn_command_line_async (action->command, NULL);
        } else {
                do_action (manager, device, action->action, timestamp);
        }
}

static void
keyboard_owner_changed (GDBusProxy *proxy, GParamSpec *property, gpointer data)
{
        refresh_accelerators (data);
}

static void
vendor_mode_changed (GDBusProxy *proxy, gchar *sender, gchar *signal, GVariant *parameters, gpointer data)
{
        CsdMediaKeysManager *manager = data;
        if (!g_str_equal (signal, "Changed") ||
            !g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(i)")))
                return;

        const CsdMediaKeysManagerPrivate *priv = manager->priv;
        const gchar *action = proxy == priv->touchpad_mode ? "touchpad-mode" :
                proxy == priv->vendor_power_mode ? "power-mode" :
                proxy == priv->vendor_brightness ? "screen-brightness" : "keyboard-backlight-mode";
        if (proxy != manager->priv->touchpad_mode || touchpad_is_present ())
                activate_desktop_action (manager, action, parameters);
}

static void
vendor_shortcut_activated (GDBusProxy *proxy, gchar *sender, gchar *signal, GVariant *parameters, gpointer data)
{
        if (!g_str_equal (signal, "Activate") ||
            !g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(s)")))
                return;
        const gchar *name;
        g_variant_get (parameters, "(&s)", &name);
        for (guint i = 0; i < G_N_ELEMENTS (key_bindings); i++) {
                if (g_str_equal (key_bindings[i].name, name)) {
                        do_action (data, NULL, key_bindings[i].action, CurrentTime);
                        break;
                }
        }
}

static void
keyboard_service_appeared (GDBusConnection *bus, const gchar *name, const gchar *owner, gpointer data)
{
        CsdMediaKeysManager *manager = data;
        CsdMediaKeysManagerPrivate *priv = manager->priv;

        GDBusProxy *proxy = csd_get_key_grabber_proxy ();
        if (proxy == NULL)
                return;
        GDBusProxy *power_mode = csd_get_power_mode_proxy ();
        if (power_mode != NULL) {
                priv->vendor_power_mode = g_object_ref (power_mode);
                g_signal_connect (power_mode, "g-signal", G_CALLBACK (vendor_mode_changed), manager);
                g_autoptr(GVariant) enabled = g_dbus_proxy_call_sync (power_mode, "GetEnabled", NULL,
                        G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL);
                if (enabled != NULL && g_variant_is_of_type (enabled, G_VARIANT_TYPE ("(b)")))
                        g_variant_get (enabled, "(b)", &priv->power_mode_enabled);
        }
        GDBusProxy *vendor_touchpad = csd_get_touchpad_mode_proxy ();
        if (vendor_touchpad != NULL) {
                priv->touchpad_mode = g_object_ref (vendor_touchpad);
                g_signal_connect (priv->touchpad_mode, "g-signal", G_CALLBACK (vendor_mode_changed), manager);
        }
        GDBusProxy *vendor_keyboard = csd_get_keyboard_backlight_proxy ();
        if (vendor_keyboard != NULL) {
                priv->keyboard_mode = g_object_ref (vendor_keyboard);
                g_signal_connect (priv->keyboard_mode, "g-signal", G_CALLBACK (vendor_mode_changed), manager);
        }
        if (priv->power_mode_enabled) {
                priv->vendor_brightness = csd_get_power_brightness_proxy ();
                if (priv->vendor_brightness != NULL) {
                        g_object_ref (priv->vendor_brightness);
                        g_signal_connect (priv->vendor_brightness, "g-signal", G_CALLBACK (vendor_mode_changed), manager);
                }
                priv->vendor_shortcuts = csd_get_shortcuts_proxy ();
                if (priv->vendor_shortcuts != NULL) {
                        g_object_ref (priv->vendor_shortcuts);
                        g_signal_connect (priv->vendor_shortcuts, "g-signal", G_CALLBACK (vendor_shortcut_activated), manager);
                }
        }
        priv->key_grabber = g_object_ref (proxy);
        g_signal_connect (priv->key_grabber, "g-signal", G_CALLBACK (keyboard_signal), manager);
        g_signal_connect (priv->key_grabber, "notify::g-name-owner", G_CALLBACK (keyboard_owner_changed), manager);
        refresh_accelerators (manager);
}

static void
keyboard_service_vanished (GDBusConnection *bus, const gchar *name, gpointer data)
{
        CsdMediaKeysManager *manager = data;
        CsdMediaKeysManagerPrivate *priv = manager->priv;

        priv->power_mode_enabled = FALSE;
        if (priv->vendor_power_mode != NULL)
                g_signal_handlers_disconnect_by_data (priv->vendor_power_mode, manager);
        if (priv->vendor_brightness != NULL)
                g_signal_handlers_disconnect_by_data (priv->vendor_brightness, manager);
        if (priv->vendor_shortcuts != NULL)
                g_signal_handlers_disconnect_by_data (priv->vendor_shortcuts, manager);
        g_clear_object (&priv->vendor_power_mode);
        g_clear_object (&priv->vendor_brightness);
        g_clear_object (&priv->vendor_shortcuts);
        if (priv->touchpad_mode != NULL)
                g_signal_handlers_disconnect_by_data (priv->touchpad_mode, manager);
        if (priv->keyboard_mode != NULL)
                g_signal_handlers_disconnect_by_data (priv->keyboard_mode, manager);
        g_clear_object (&priv->touchpad_mode);
        g_clear_object (&priv->keyboard_mode);
        if (priv->key_grabber != NULL) {
                unregister_accelerators (manager);
                g_signal_handlers_disconnect_by_data (priv->key_grabber, manager);
                g_clear_object (&priv->key_grabber);
        }
}

static void
start_keyboard_grabber (CsdMediaKeysManager *manager)
{
        CsdMediaKeysManagerPrivate *priv = manager->priv;

        priv->key_settings = g_settings_new (KEYBINDINGS_SCHEMA);
        priv->custom_keys = g_ptr_array_new_with_free_func (g_object_unref);
        priv->accelerators = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, registered_action_free);
        g_signal_connect (priv->key_settings, "changed", G_CALLBACK (bindings_changed), manager);
        priv->keyboard_watch = g_bus_watch_name (G_BUS_TYPE_SYSTEM, "com.vos.KeyboardGrabber",
                G_BUS_NAME_WATCHER_FLAGS_NONE, keyboard_service_appeared, keyboard_service_vanished, manager, NULL);
}

static void
stop_keyboard_grabber (CsdMediaKeysManager *manager)
{
        CsdMediaKeysManagerPrivate *priv = manager->priv;

        if (priv->keyboard_watch != 0) {
                g_bus_unwatch_name (priv->keyboard_watch);
                priv->keyboard_watch = 0;
        }
        keyboard_service_vanished (NULL, NULL, manager);
        g_clear_object (&priv->key_settings);
        g_clear_pointer (&priv->custom_keys, g_ptr_array_unref);
        g_clear_pointer (&priv->accelerators, g_hash_table_unref);
}

static gboolean
start_media_keys_idle_cb (CsdMediaKeysManager *manager)
{
        g_debug ("Starting media_keys manager");

        gvc_mixer_control_open (manager->priv->volume);

        /* Sound events */
        ca_context_create (&manager->priv->ca);
        ca_context_set_driver (manager->priv->ca, "pulse");
        ca_context_change_props (manager->priv->ca, 0,
                                 CA_PROP_APPLICATION_ID, "org.gnome.VolumeControl",
                                 NULL);

        /* for the power plugin interface code */
        manager->priv->power_settings = g_settings_new (SETTINGS_POWER_DIR);

        /* Logic from http://git.gnome.org/browse/gnome-shell/tree/js/ui/status/accessibility.js#n163 */
        manager->priv->interface_settings = g_settings_new (SETTINGS_INTERFACE_DIR);
        g_signal_connect (G_OBJECT (manager->priv->interface_settings), "changed::gtk-theme",
			  G_CALLBACK (update_theme_settings), manager);
        g_signal_connect (G_OBJECT (manager->priv->interface_settings), "changed::icon-theme",
			  G_CALLBACK (update_theme_settings), manager);
	manager->priv->gtk_theme = g_settings_get_string (manager->priv->interface_settings, "gtk-theme");
	if (g_str_equal (manager->priv->gtk_theme, HIGH_CONTRAST)) {
		g_free (manager->priv->gtk_theme);
		manager->priv->gtk_theme = NULL;
	}
	manager->priv->icon_theme = g_settings_get_string (manager->priv->interface_settings, "icon-theme");

        init_screens (manager);

        g_debug ("Starting mpris controller");
        manager->priv->mpris_controller = mpris_controller_new ();
        start_keyboard_grabber (manager);


        manager->priv->start_idle_id = 0;

        return FALSE;
}

gboolean
csd_media_keys_manager_start (CsdMediaKeysManager *manager,
                              GError             **error)
{
        const char * const subsystems[] = { "input", "usb", "sound", NULL };


#ifdef HAVE_GUDEV
        manager->priv->streams = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
        manager->priv->udev_client = g_udev_client_new (subsystems);
#endif

        /* initialise Volume handler
         *
         * We do this one here to force checking gstreamer cache, etc.
         * The rest (grabbing and setting the keys) can happen in an
         * idle.
         */


        manager->priv->volume = gvc_mixer_control_new ("Cinnamon Volume Control Media Keys");

        g_signal_connect (manager->priv->volume,
                          "state-changed",
                          G_CALLBACK (on_control_state_changed),
                          manager);
        g_signal_connect (manager->priv->volume,
                          "default-sink-changed",
                          G_CALLBACK (on_control_default_sink_changed),
                          manager);
        g_signal_connect (manager->priv->volume,
                          "stream-removed",
                          G_CALLBACK (on_control_stream_removed),
                          manager);


        manager->priv->start_idle_id = g_idle_add ((GSourceFunc) start_media_keys_idle_cb, manager);

        register_manager (manager_object);


        return TRUE;
}

void
csd_media_keys_manager_stop (CsdMediaKeysManager *manager)
{
        CsdMediaKeysManagerPrivate *priv = manager->priv;
        GSList *ls;
        GList *l;

        g_debug ("Stopping media_keys manager");
        stop_keyboard_grabber (manager);
        if (priv->media_registration != 0) {
                g_dbus_connection_unregister_object (priv->connection, priv->media_registration);
                priv->media_registration = 0;
        }

        if (priv->bus_cancellable != NULL) {
                g_cancellable_cancel (priv->bus_cancellable);
                g_object_unref (priv->bus_cancellable);
                priv->bus_cancellable = NULL;
        }

        if (manager->priv->ca) {
                ca_context_destroy (manager->priv->ca);
                manager->priv->ca = NULL;
        }

#ifdef HAVE_GUDEV
        if (priv->streams) {
                g_hash_table_destroy (priv->streams);
                priv->streams = NULL;
        }
        if (priv->udev_client) {
                g_object_unref (priv->udev_client);
                priv->udev_client = NULL;
        }
#endif /* HAVE_GUDEV */

        if (priv->logind_proxy) {
                g_object_unref (priv->logind_proxy);
                priv->logind_proxy = NULL;
        }

        if (priv->power_settings) {
                g_object_unref (priv->power_settings);
                priv->power_settings = NULL;
        }

        if (priv->power_screen_proxy) {
                g_object_unref (priv->power_screen_proxy);
                priv->power_screen_proxy = NULL;
        }

        g_clear_handle_id (&priv->screen_step_id, g_source_remove);
        g_clear_object (&priv->power_mode_proxy);
        if (priv->power_keyboard_proxy) {
                g_object_unref (priv->power_keyboard_proxy);
                priv->power_keyboard_proxy = NULL;
        }

        if (priv->mpris_controller) {
                g_object_unref (priv->mpris_controller);
                priv->mpris_controller = NULL;
        }

        if (priv->upower_proxy) {
                g_object_unref (priv->upower_proxy);
                priv->upower_proxy = NULL;
        }

        if (priv->cancellable != NULL) {
                g_cancellable_cancel (priv->cancellable);
                g_object_unref (priv->cancellable);
                priv->cancellable = NULL;
        }

        if (priv->introspection_data) {
                g_dbus_node_info_unref (priv->introspection_data);
                priv->introspection_data = NULL;
        }


        if (priv->connection != NULL) {
                g_object_unref (priv->connection);
                priv->connection = NULL;
        }



        if (priv->screens != NULL) {
                g_slist_free (priv->screens);
                priv->screens = NULL;
        }

        if (priv->stream) {
                g_object_unref (priv->stream);
                priv->stream = NULL;
        }

        if (priv->volume) {
                g_object_unref (priv->volume);
                priv->volume = NULL;
        }

        if (priv->dialog != NULL) {
                gtk_widget_destroy (priv->dialog);
                priv->dialog = NULL;
        }

        if (priv->media_players != NULL) {
                for (l = priv->media_players; l; l = l->next) {
                        MediaPlayer *mp = l->data;
                        g_free (mp->application);
                        g_free (mp);
                }
                g_list_free (priv->media_players);
                priv->media_players = NULL;
        }
}

static GObject *
csd_media_keys_manager_constructor (GType                  type,
                              guint                  n_construct_properties,
                              GObjectConstructParam *construct_properties)
{
        CsdMediaKeysManager      *media_keys_manager;

        media_keys_manager = CSD_MEDIA_KEYS_MANAGER (G_OBJECT_CLASS (csd_media_keys_manager_parent_class)->constructor (type,
                                                                                                      n_construct_properties,
                                                                                                      construct_properties));

        return G_OBJECT (media_keys_manager);
}

static void
csd_media_keys_manager_class_init (CsdMediaKeysManagerClass *klass)
{
        GObjectClass   *object_class = G_OBJECT_CLASS (klass);

        object_class->constructor = csd_media_keys_manager_constructor;
        object_class->finalize = csd_media_keys_manager_finalize;

        g_type_class_add_private (klass, sizeof (CsdMediaKeysManagerPrivate));
}

static void
inhibit_done (GObject      *source,
              GAsyncResult *result,
              gpointer      user_data)
{
        GDBusProxy *proxy = G_DBUS_PROXY (source);
        CsdMediaKeysManager *manager = CSD_MEDIA_KEYS_MANAGER (user_data);
        GError *error = NULL;
        GVariant *res;
        GUnixFDList *fd_list = NULL;
        gint idx;

        res = g_dbus_proxy_call_with_unix_fd_list_finish (proxy, &fd_list, result, &error);
        if (res == NULL) {
                g_warning ("Unable to inhibit keypresses: %s", error->message);
                g_error_free (error);
        } else {
                g_variant_get (res, "(h)", &idx);
                manager->priv->inhibit_keys_fd = g_unix_fd_list_get (fd_list, idx, &error);
                if (manager->priv->inhibit_keys_fd == -1) {
                        g_warning ("Failed to receive system inhibitor fd: %s", error->message);
                        g_error_free (error);
                }
                g_debug ("System inhibitor fd is %d", manager->priv->inhibit_keys_fd);
                g_object_unref (fd_list);
                g_variant_unref (res);
        }
}

static void
csd_media_keys_manager_init (CsdMediaKeysManager *manager)
{
        GError *error;
        GDBusConnection *bus;

        error = NULL;
        manager->priv = CSD_MEDIA_KEYS_MANAGER_GET_PRIVATE (manager);

        bus = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, &error);
        if (bus == NULL) {
                g_warning ("Failed to connect to system bus: %s",
                           error->message);
                g_error_free (error);
                return;
        }

        manager->priv->logind_proxy =
                g_dbus_proxy_new_sync (bus,
                                       0,
                                       NULL,
                                       SYSTEMD_DBUS_NAME,
                                       SYSTEMD_DBUS_PATH,
                                       SYSTEMD_DBUS_INTERFACE,
                                       NULL,
                                       &error);

        if (manager->priv->logind_proxy == NULL) {
                g_warning ("Failed to connect to systemd: %s",
                           error->message);
                g_error_free (error);
        }

        g_object_unref (bus);

        g_debug ("Adding system inhibitors for power keys");
        manager->priv->inhibit_keys_fd = -1;
        g_dbus_proxy_call_with_unix_fd_list (manager->priv->logind_proxy,
                                             "Inhibit",
                                             g_variant_new ("(ssss)",
                                                            "handle-power-key:handle-suspend-key:handle-hibernate-key",
                                                            g_get_user_name (),
                                                            "Cinnamon handling keypresses",
                                                            "block"),
                                             0,
                                             G_MAXINT,
                                             NULL,
                                             NULL,
                                             inhibit_done,
                                             manager);

}

static void
csd_media_keys_manager_finalize (GObject *object)
{
        CsdMediaKeysManager *media_keys_manager;

        g_return_if_fail (object != NULL);
        g_return_if_fail (CSD_IS_MEDIA_KEYS_MANAGER (object));

        media_keys_manager = CSD_MEDIA_KEYS_MANAGER (object);

        g_return_if_fail (media_keys_manager->priv != NULL);

        if (media_keys_manager->priv->start_idle_id != 0) {
            g_source_remove (media_keys_manager->priv->start_idle_id);
            media_keys_manager->priv->start_idle_id = 0;
        }
        if (media_keys_manager->priv->inhibit_keys_fd != -1)
            close (media_keys_manager->priv->inhibit_keys_fd);

        G_OBJECT_CLASS (csd_media_keys_manager_parent_class)->finalize (object);
}

static void
xrandr_ready_cb (GObject             *source_object,
                 GAsyncResult        *res,
                 CsdMediaKeysManager *manager)
{
        GError *error = NULL;

        manager->priv->xrandr_proxy = g_dbus_proxy_new_finish (res, &error);
        if (manager->priv->xrandr_proxy == NULL) {
                g_warning ("Failed to get proxy for XRandR operations: %s", error->message);
                g_error_free (error);
        }
}

static void
upower_ready_cb (GObject             *source_object,
                 GAsyncResult        *res,
                 CsdMediaKeysManager *manager)
{
        GError *error = NULL;

        manager->priv->upower_proxy = g_dbus_proxy_new_finish (res, &error);
        if (manager->priv->upower_proxy == NULL) {
                g_warning ("Failed to get proxy for upower: %s",
                           error->message);
                g_error_free (error);
        }
}

static void
power_screen_ready_cb (GObject             *source_object,
                       GAsyncResult        *res,
                       CsdMediaKeysManager *manager)
{
        GError *error = NULL;

        manager->priv->power_screen_proxy = g_dbus_proxy_new_finish (res, &error);
        if (manager->priv->power_screen_proxy == NULL) {
                g_warning ("Failed to get proxy for power (screen): %s",
                           error->message);
                g_error_free (error);
        }
}

static void
power_mode_ready_cb (GObject *source, GAsyncResult *result, gpointer data)
{
        CsdMediaKeysManager *self = data;
        GDBusProxy *proxy = g_dbus_proxy_new_finish (result, NULL);
        if (self->priv->connection != NULL)
                self->priv->power_mode_proxy = proxy;
        else
                g_clear_object (&proxy);
        g_object_unref (self);
}

static void
power_keyboard_ready_cb (GObject             *source_object,
                         GAsyncResult        *res,
                         CsdMediaKeysManager *manager)
{
        GError *error = NULL;

        manager->priv->power_keyboard_proxy = g_dbus_proxy_new_finish (res, &error);
        if (manager->priv->power_keyboard_proxy == NULL) {
                g_warning ("Failed to get proxy for power (keyboard): %s",
                           error->message);
                g_error_free (error);
        }
}

static void
on_bus_gotten (GObject             *source_object,
               GAsyncResult        *res,
               CsdMediaKeysManager *manager)
{
        GDBusConnection *connection;
        GError *error = NULL;

        if (manager->priv->bus_cancellable == NULL ||
            g_cancellable_is_cancelled (manager->priv->bus_cancellable)) {
                g_warning ("Operation has been cancelled, so not retrieving session bus");
                return;
        }

        connection = g_bus_get_finish (res, &error);
        if (connection == NULL) {
                g_warning ("Could not get session bus: %s", error->message);
                g_error_free (error);
                return;
        }
        manager->priv->connection = connection;

        manager->priv->media_registration = g_dbus_connection_register_object (connection,
                                           CSD_MEDIA_KEYS_DBUS_PATH,
                                           manager->priv->introspection_data->interfaces[0],
                                           &interface_vtable,
                                           manager,
                                           NULL,
                                           NULL);

        g_dbus_proxy_new (connection, G_DBUS_PROXY_FLAGS_NONE, NULL,
                          "org.freedesktop.SettingsDaemon", "/org/freedesktop/SettingsDaemon/Power",
                          "org.freedesktop.SettingsDaemon.Power", manager->priv->bus_cancellable,
                          power_mode_ready_cb, g_object_ref (manager));

        g_dbus_proxy_new (manager->priv->connection,
                          G_DBUS_PROXY_FLAGS_NONE,
                          NULL,
                          "org.freedesktop.SettingsDaemon",
                          "/org/freedesktop/SettingsDaemon/XRANDR",
                          "org.freedesktop.SettingsDaemon.XRANDR_2",
                          NULL,
                          (GAsyncReadyCallback) xrandr_ready_cb,
                          manager);

        g_dbus_proxy_new (manager->priv->connection,
                          G_DBUS_PROXY_FLAGS_NONE,
                          NULL,
                          "org.freedesktop.SettingsDaemon",
                          "/org/freedesktop/SettingsDaemon/Power",
                          "org.freedesktop.SettingsDaemon.Power.Screen",
                          NULL,
                          (GAsyncReadyCallback) power_screen_ready_cb,
                          manager);

        g_dbus_proxy_new (manager->priv->connection,
                          G_DBUS_PROXY_FLAGS_NONE,
                          NULL,
                          "org.freedesktop.SettingsDaemon",
                          "/org/freedesktop/SettingsDaemon/Power",
                          "org.freedesktop.SettingsDaemon.Power.Keyboard",
                          NULL,
                          (GAsyncReadyCallback) power_keyboard_ready_cb,
                          manager);
}

static void
register_manager (CsdMediaKeysManager *manager)
{
        manager->priv->introspection_data = g_dbus_node_info_new_for_xml (introspection_xml, NULL);
        manager->priv->bus_cancellable = g_cancellable_new ();
        g_assert (manager->priv->introspection_data != NULL);

        g_bus_get (G_BUS_TYPE_SESSION,
                   manager->priv->bus_cancellable,
                   (GAsyncReadyCallback) on_bus_gotten,
                   manager);

        g_dbus_proxy_new_for_bus (G_BUS_TYPE_SYSTEM,
                                  G_DBUS_PROXY_FLAGS_NONE,
                                  NULL,
                                  "org.freedesktop.UPower",
                                  "/org/freedesktop/UPower",
                                  "org.freedesktop.UPower",
                                  NULL,
                                  (GAsyncReadyCallback) upower_ready_cb,
                                  manager);
}

CsdMediaKeysManager *
csd_media_keys_manager_new (void)
{
        if (manager_object != NULL) {
                g_object_ref (manager_object);
        } else {
                manager_object = g_object_new (CSD_TYPE_MEDIA_KEYS_MANAGER, NULL);
                g_object_add_weak_pointer (manager_object,
                                           (gpointer *) &manager_object);
        }

        return CSD_MEDIA_KEYS_MANAGER (manager_object);
}
