/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2007 Rodrigo Moya
 * Copyright (C) 2007 William Jon McCann <mccann@jhu.edu>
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
#include <time.h>

#include <X11/Xatom.h>

#include <glib.h>
#include <glib/gi18n.h>
#include <gdk/gdk.h>
#include <gdk/gdkx.h>
#include <gtk/gtk.h>

#include "csd-desktop.h"
#include "wm-button-layout-translation.h"
#include "csd-xsettings-gnome.h"
#include "csd-enums.h"
#include "cdos-xsettings-manager.h"
#include "csd-xsettings-gtk.h"
#include "xsettings-manager.h"
#include "fontconfig-monitor.h"

#define CDOS_XSETTINGS_MANAGER_GET_PRIVATE(o) (G_TYPE_INSTANCE_GET_PRIVATE ((o), CDOS_TYPE_XSETTINGS_MANAGER, CdosSettingsXSettingsManagerPrivate))

#define MOUSE_SETTINGS_SCHEMA     "org.cdos.settings-daemon.peripherals.mouse"
#define INTERFACE_SETTINGS_SCHEMA "org.cdos.desktop.interface"
#define SOUND_SETTINGS_SCHEMA     "org.cdos.desktop.sound"
#define PRIVACY_SETTINGS_SCHEMA   "org.cdos.desktop.privacy"

#define XSETTINGS_PLUGIN_SCHEMA "org.cdos.settings-daemon.plugins.xsettings"
#define XSETTINGS_OVERRIDE_KEY  "overrides"

#define GTK_MODULES_DISABLED_KEY "disabled-gtk-modules"
#define GTK_MODULES_ENABLED_KEY  "enabled-gtk-modules"

#define TEXT_SCALING_FACTOR_KEY "text-scaling-factor"
#define CURSOR_SIZE_KEY "cursor-size"

#define FONT_ANTIALIASING_KEY "antialiasing"
#define FONT_HINTING_KEY      "hinting"
#define FONT_RGBA_ORDER_KEY   "rgba-order"

/* Use a common DPI baseline so that text size is consistent across screens. */
#define DPI_FALLBACK 96

typedef struct _TranslationEntry TranslationEntry;
typedef void (* TranslationFunc) (CdosSettingsXSettingsManager *manager,
                                  TranslationEntry      *trans,
                                  GVariant              *value);

struct _TranslationEntry {
        const char     *gsettings_schema;
        const char     *gsettings_key;
        const char     *xsetting_name;

        TranslationFunc translate;
};

struct CdosSettingsXSettingsManagerPrivate
{
        guint              start_idle_id;
        XSettingsManager **managers;
        GHashTable        *settings;

        GSettings         *plugin_settings;
        fontconfig_monitor_handle_t *fontconfig_handle;

        CsdXSettingsGtk   *gtk;
        GObject           *gnome;
        GDBusConnection   *bus;
        guint              monitors_subscription;
        gboolean           terminated;

        guint              notify_idle_id;
};

#define CSD_XSETTINGS_ERROR csd_xsettings_error_quark ()

enum {
        CSD_XSETTINGS_ERROR_INIT
};

static void     cdos_xsettings_manager_class_init  (CdosSettingsXSettingsManagerClass *klass);
static void     cdos_xsettings_manager_init        (CdosSettingsXSettingsManager      *xsettings_manager);
static void     cdos_xsettings_manager_finalize    (GObject                  *object);

G_DEFINE_TYPE (CdosSettingsXSettingsManager, cdos_xsettings_manager, G_TYPE_OBJECT)

static gpointer manager_object = NULL;

static GQuark
csd_xsettings_error_quark (void)
{
        return g_quark_from_static_string ("csd-xsettings-error-quark");
}

static void
translate_bool_int (CdosSettingsXSettingsManager *manager,
                    TranslationEntry      *trans,
                    GVariant              *value)
{
        int i;

        for (i = 0; manager->priv->managers [i]; i++) {
                xsettings_manager_set_int (manager->priv->managers [i], trans->xsetting_name,
                                           g_variant_get_boolean (value));
        }
}

static void
translate_int_int (CdosSettingsXSettingsManager *manager,
                   TranslationEntry      *trans,
                   GVariant              *value)
{
        int i;

        for (i = 0; manager->priv->managers [i]; i++) {
                xsettings_manager_set_int (manager->priv->managers [i], trans->xsetting_name,
                                           g_variant_get_int32 (value));
        }
}

static void
translate_string_string (CdosSettingsXSettingsManager *manager,
                         TranslationEntry      *trans,
                         GVariant              *value)
{
        int i;

        for (i = 0; manager->priv->managers [i]; i++) {
                xsettings_manager_set_string (manager->priv->managers [i],
                                              trans->xsetting_name,
                                              g_variant_get_string (value, NULL));
        }
}

static void
translate_button_layout (CdosSettingsXSettingsManager *manager,
                                 TranslationEntry      *trans,
                                 GVariant              *value)
{
        g_autofree gchar *layout = g_variant_dup_string (value, NULL);

        translate_wm_button_layout_to_gtk (layout);
        for (guint i = 0; manager->priv->managers[i]; i++)
                xsettings_manager_set_string (manager->priv->managers[i], trans->xsetting_name, layout);
}

static TranslationEntry translations[] = {
        { "org.cdos.settings-daemon.peripherals.mouse", "double-click", "Net/DoubleClickTime", translate_int_int },
        { "org.cdos.settings-daemon.peripherals.mouse", "drag-threshold", "Net/DndDragThreshold", translate_int_int },
        { "org.cdos.desktop.interface", "font-name", "Gtk/FontName", translate_string_string },
        { "org.cdos.desktop.interface", "gtk-key-theme", "Gtk/KeyThemeName", translate_string_string },
        { "org.cdos.desktop.interface", "cursor-blink", "Net/CursorBlink", translate_bool_int },
        { "org.cdos.desktop.interface", "cursor-blink-time", "Net/CursorBlinkTime", translate_int_int },
        { "org.cdos.desktop.interface", "cursor-blink-timeout", "Gtk/CursorBlinkTimeout", translate_int_int },
        { "org.cdos.desktop.interface", "gtk-theme", "Net/ThemeName", translate_string_string },
        { "org.cdos.desktop.interface", "gtk-im-module", "Gtk/IMModule", translate_string_string },
        { "org.cdos.desktop.interface", "icon-theme", "Net/IconThemeName", translate_string_string },
        { "org.cdos.desktop.interface", "enable-animations", "Gtk/EnableAnimations", translate_bool_int },
        { "org.cdos.desktop.interface", "cursor-theme", "Gtk/CursorThemeName", translate_string_string },
        { "org.cdos.desktop.privacy", "recent-files-max-age", "Gtk/RecentFilesMaxAge", translate_int_int },
        { "org.cdos.desktop.privacy", "remember-recent-files", "Gtk/RecentFilesEnabled", translate_bool_int },
        { "org.cdos.settings-daemon.plugins.xsettings", "show-input-method-menu", "Gtk/ShowInputMethodMenu", translate_bool_int },
        { "org.cdos.settings-daemon.plugins.xsettings", "show-unicode-menu", "Gtk/ShowUnicodeMenu", translate_bool_int },
        { "org.cdos.settings-daemon.plugins.xsettings", "automatic-mnemonics", "Gtk/AutoMnemonics", translate_bool_int },
        { "org.cdos.desktop.sound", "theme-name", "Net/SoundThemeName", translate_string_string },
        { "org.cdos.desktop.sound", "event-sounds", "Net/EnableEventSounds", translate_bool_int },
        { "org.cdos.desktop.sound", "input-feedback-sounds", "Net/EnableInputFeedbackSounds", translate_bool_int },
        { "org.gnome.desktop.wm.preferences", "button-layout", "Gtk/DecorationLayout", translate_button_layout },
};

static void
set_fixed_settings (XSettingsManager *manager)
{
        xsettings_manager_set_int (manager, "Gtk/MenuImages", 0);
        xsettings_manager_set_int (manager, "Gtk/ButtonImages", 0);
        xsettings_manager_set_int (manager, "Gtk/ShowInputMethodMenu", 0);
        xsettings_manager_set_int (manager, "Gtk/ShowUnicodeMenu", 0);
        xsettings_manager_set_int (manager, "Gtk/AutoMnemonics", 1);
        xsettings_manager_set_int (manager, "Gtk/DialogsUseHeader", 1);
        xsettings_manager_set_int (manager, "Gtk/ShellShowsAppMenu", 0);
        xsettings_manager_set_string (manager, "Gtk/ColorPalette", "black:white:gray50:red:purple:blue:light blue:green:yellow:orange:lavender:brown:goldenrod4:dodger blue:pink:light green:gray10:gray30:gray75:gray90");
        xsettings_manager_set_string (manager, "Net/FallbackIconTheme", "gnome");
        xsettings_manager_set_string (manager, "Gtk/ToolbarStyle", "both-horiz");
        xsettings_manager_set_string (manager, "Gtk/ToolbarIconSize", "large");
        xsettings_manager_set_int (manager, "Gtk/CanChangeAccels", 0);
        xsettings_manager_set_int (manager, "Gtk/TimeoutInitial", 200);
        xsettings_manager_set_int (manager, "Gtk/TimeoutRepeat", 20);
        xsettings_manager_set_string (manager, "Gtk/ColorScheme", "");
        xsettings_manager_set_string (manager, "Gtk/IMPreeditStyle", "callback");
        xsettings_manager_set_string (manager, "Gtk/IMStatusStyle", "callback");
        xsettings_manager_set_string (manager, "Gtk/MenuBarAccel", "F10");
}

static gboolean
notify_idle (gpointer data)
{
        CdosSettingsXSettingsManager *manager = data;
        gint i;
        for (i = 0; manager->priv->managers [i]; i++) {
                xsettings_manager_notify (manager->priv->managers[i]);
        }
        manager->priv->notify_idle_id = 0;
        return G_SOURCE_REMOVE;
}

static void
queue_notify (CdosSettingsXSettingsManager *manager)
{
        if (manager->priv->notify_idle_id != 0)
                return;

        manager->priv->notify_idle_id = g_idle_add (notify_idle, manager);
}

static double
get_dpi_from_gsettings (CdosSettingsXSettingsManager *manager)
{
	GSettings  *interface_settings;
        double      dpi;
        double      factor;

	interface_settings = g_hash_table_lookup (manager->priv->settings, INTERFACE_SETTINGS_SCHEMA);
        factor = g_settings_get_double (interface_settings, TEXT_SCALING_FACTOR_KEY);

	dpi = DPI_FALLBACK;

        return dpi * factor;
}

static void
set_session_variable (GDBusConnection *bus, const gchar *key, const gchar *value)
{
        g_autoptr(GError) error = NULL;
        g_autoptr(GVariant) result = g_dbus_connection_call_sync (
                bus, "org.gnome.SessionManager", "/org/gnome/SessionManager",
                "org.gnome.SessionManager", "Setenv", g_variant_new ("(ss)", key, value),
                NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, 3000, NULL, &error);

        if (result == NULL)
                g_warning ("There was a problem when setting %s=%s: %s", key, value, error->message);
}

static int
get_window_scale (CdosSettingsXSettingsManager *manager)
{
        GDBusConnection *bus = manager->priv->bus;

        if (is_found_desktop_env ()) {
                g_autoptr(GError) error = NULL;
                g_autoptr(GVariant) result = g_dbus_connection_call_sync (
                        bus, "org.gnome.Mutter.DisplayConfig", "/org/gnome/Mutter/DisplayConfig",
                        "org.gnome.Mutter.DisplayConfig", "GetCurrentState", NULL,
                        G_VARIANT_TYPE ("(ua((ssss)a(siiddada{sv})a{sv})a(iiduba(ssss)a{sv})a{sv})"),
                        G_DBUS_CALL_FLAGS_NO_AUTO_START, 3000, NULL, &error);
                gint scale = 1;

                if (result == NULL) {
                        g_warning ("Failed to get current display configuration state: %s", error->message);
                        return 1;
                }

                g_autoptr(GVariant) properties = g_variant_get_child_value (result, 3);
                if (!g_variant_lookup (properties, "legacy-ui-scaling-factor", "i", &scale) || scale < 1) {
                        g_warning ("Failed to get current UI legacy scaling factor");
                        return 1;
                }
                return scale;
        }

        g_autoptr(GSettingsSchema) schema = g_settings_schema_source_lookup (
                g_settings_schema_source_get_default (), "org.mate.interface", TRUE);
        if (schema != NULL && g_settings_schema_has_key (schema, "window-scaling-factor")) {
                g_autoptr(GSettings) mate = g_settings_new_full (schema, NULL, NULL);

                if (g_settings_get_int (mate, "window-scaling-factor") == 2) {
                        set_session_variable (bus, "QT_AUTO_SCREEN_SCALE_FACTOR", "0");
                        set_session_variable (bus, "QT_SCALE_FACTOR", "2");
                        set_session_variable (bus, "QT_FONT_DPI", "96");
                        return 2;
                }
        }
        return 1;
}

typedef struct {
        gboolean    antialias;
        gboolean    hinting;
        int         scaled_dpi;
        int         dpi;
        int         window_scale;
        int         cursor_size;
        gchar      *cursor_theme;
        const char *rgba;
        const char *hintstyle;
} CdosSettingsXftSettings;

/* Read GSettings and determine the appropriate Xft settings based on them. */
static void
xft_settings_get (CdosSettingsXSettingsManager *manager,
                  CdosSettingsXftSettings      *settings)
{
        GSettings  *interface_settings;
        CsdFontAntialiasingMode antialiasing;
        CsdFontHinting hinting;
        CsdFontRgbaOrder order;
        gboolean use_rgba = FALSE;
        double dpi;
        int cursor_size;

        interface_settings = g_hash_table_lookup (manager->priv->settings, INTERFACE_SETTINGS_SCHEMA);

        antialiasing = g_settings_get_enum (manager->priv->plugin_settings, FONT_ANTIALIASING_KEY);
        hinting = g_settings_get_enum (manager->priv->plugin_settings, FONT_HINTING_KEY);
        order = g_settings_get_enum (manager->priv->plugin_settings, FONT_RGBA_ORDER_KEY);

        settings->antialias = (antialiasing != CSD_FONT_ANTIALIASING_MODE_NONE);
        settings->hinting = (hinting != CSD_FONT_HINTING_NONE);

        settings->window_scale = get_window_scale (manager);
        dpi = get_dpi_from_gsettings (manager);
        settings->dpi = dpi * 1024; /* Xft wants 1/1024ths of an inch */
        settings->scaled_dpi = dpi * settings->window_scale * 1024;
        cursor_size = g_settings_get_int (interface_settings, CURSOR_SIZE_KEY);
        settings->cursor_size = cursor_size * settings->window_scale;
        settings->cursor_theme = g_settings_get_string (interface_settings, "cursor-theme");

        settings->rgba = "rgb";
        settings->hintstyle = "hintfull";

        switch (hinting) {
        case CSD_FONT_HINTING_NONE:
                settings->hintstyle = "hintnone";
                break;
        case CSD_FONT_HINTING_SLIGHT:
                settings->hintstyle = "hintslight";
                break;
        case CSD_FONT_HINTING_MEDIUM:
                settings->hintstyle = "hintmedium";
                break;
        case CSD_FONT_HINTING_FULL:
                settings->hintstyle = "hintfull";
                break;
        }

        switch (order) {
        case CSD_FONT_RGBA_ORDER_RGBA:
                settings->rgba = "rgba";
                break;
        case CSD_FONT_RGBA_ORDER_RGB:
                settings->rgba = "rgb";
                break;
        case CSD_FONT_RGBA_ORDER_BGR:
                settings->rgba = "bgr";
                break;
        case CSD_FONT_RGBA_ORDER_VRGB:
                settings->rgba = "vrgb";
                break;
        case CSD_FONT_RGBA_ORDER_VBGR:
                settings->rgba = "vbgr";
                break;
        }

        switch (antialiasing) {
        case CSD_FONT_ANTIALIASING_MODE_NONE:
                settings->antialias = 0;
                break;
        case CSD_FONT_ANTIALIASING_MODE_GRAYSCALE:
                settings->antialias = 1;
                break;
        case CSD_FONT_ANTIALIASING_MODE_RGBA:
                settings->antialias = 1;
                use_rgba = TRUE;
        }

        if (!use_rgba) {
                settings->rgba = "none";
        }
}

static void
xft_settings_set_xsettings (CdosSettingsXSettingsManager *manager,
                            CdosSettingsXftSettings      *settings)
{
        int i;


        for (i = 0; manager->priv->managers [i]; i++) {
                xsettings_manager_set_int (manager->priv->managers [i], "Xft/Antialias", settings->antialias);
                xsettings_manager_set_int (manager->priv->managers [i], "Xft/Hinting", settings->hinting);
                xsettings_manager_set_string (manager->priv->managers [i], "Xft/HintStyle", settings->hintstyle);
                xsettings_manager_set_int (manager->priv->managers [i], "Gdk/WindowScalingFactor", settings->window_scale);
                xsettings_manager_set_int (manager->priv->managers [i], "Gdk/UnscaledDPI", settings->dpi);
                xsettings_manager_set_int (manager->priv->managers [i], "Xft/DPI", settings->scaled_dpi);
                xsettings_manager_set_string (manager->priv->managers [i], "Xft/RGBA", settings->rgba);
                xsettings_manager_set_int (manager->priv->managers [i], "Gtk/CursorThemeSize", settings->cursor_size);
                xsettings_manager_set_string (manager->priv->managers [i], "Gtk/CursorThemeName", settings->cursor_theme);
        }
}

static void
update_property (GString *props, const gchar* key, const gchar* value)
{
        gchar* needle;
        size_t needle_len;
        gchar* found = NULL;

        /* update an existing property */
        needle = g_strconcat (key, ":", NULL);
        needle_len = strlen (needle);
        if (g_str_has_prefix (props->str, needle))
                found = props->str;
        else 
            found = strstr (props->str, needle);

        if (found) {
                size_t value_index;
                gchar* end;

                end = strchr (found, '\n');
                value_index = (found - props->str) + needle_len + 1;
                g_string_erase (props, value_index, end ? (end - found - needle_len) : -1);
                g_string_insert (props, value_index, "\n");
                g_string_insert (props, value_index, value);
        } else {
                g_string_append_printf (props, "%s:\t%s\n", key, value);
        }

	g_free (needle);
}

static void
xft_settings_set_xresources (CdosSettingsXftSettings *settings)
{
        GString    *add_string;
        char        dpibuf[G_ASCII_DTOSTR_BUF_SIZE];
        Display    *dpy;


        /* get existing properties */
        dpy = XOpenDisplay (NULL);
        g_return_if_fail (dpy != NULL);
        add_string = g_string_new (XResourceManagerString (dpy));

        g_debug("xft_settings_set_xresources: orig res '%s'", add_string->str);

        update_property (add_string, "Xft.dpi",
                                g_ascii_dtostr (dpibuf, sizeof (dpibuf), (double) settings->scaled_dpi / 1024.0));
        update_property (add_string, "Xft.antialias",
                                settings->antialias ? "1" : "0");
        update_property (add_string, "Xft.hinting",
                                settings->hinting ? "1" : "0");
        update_property (add_string, "Xft.hintstyle",
                                settings->hintstyle);
        update_property (add_string, "Xft.rgba",
                                settings->rgba);

        g_autofree gchar *cursor_size = g_strdup_printf ("%d", settings->cursor_size);
        update_property (add_string, "Xcursor.size", cursor_size);
        update_property (add_string, "Xcursor.theme", settings->cursor_theme);

        g_debug("xft_settings_set_xresources: new res '%s'", add_string->str);

        /* Set the new X property */
        XChangeProperty(dpy, RootWindow (dpy, 0),
                        XA_RESOURCE_MANAGER, XA_STRING, 8, PropModeReplace, (const unsigned char *) add_string->str, add_string->len);
        XCloseDisplay (dpy);

        g_string_free (add_string, TRUE);

}

/* We mirror the Xft properties both through XSETTINGS and through
 * X resources
 */
static void
update_xft_settings (CdosSettingsXSettingsManager *manager)
{
        CdosSettingsXftSettings settings;


        xft_settings_get (manager, &settings);
        xft_settings_set_xsettings (manager, &settings);
        xft_settings_set_xresources (&settings);
        g_free (settings.cursor_theme);

}

static void
xft_callback (GSettings             *settings,
              const gchar           *key,
              CdosSettingsXSettingsManager *manager)
{
        update_xft_settings (manager);
        queue_notify (manager);
}

static void
monitors_changed (GDBusConnection *bus, const gchar *sender, const gchar *path,
                  const gchar *interface, const gchar *signal, GVariant *parameters,
                  gpointer data)
{
        xft_callback (NULL, NULL, data);
}

static void
override_callback (GSettings             *settings,
                   const gchar           *key,
                   CdosSettingsXSettingsManager *manager)
{
        GVariant *value;
        int i;

        value = g_settings_get_value (settings, XSETTINGS_OVERRIDE_KEY);

        for (i = 0; manager->priv->managers[i]; i++) {
                xsettings_manager_set_overrides (manager->priv->managers[i], value);
        }
        queue_notify (manager);

        g_variant_unref (value);
}

static void
plugin_callback (GSettings             *settings,
                 const char            *key,
                 CdosSettingsXSettingsManager *manager)
{
        if (g_str_equal (key, GTK_MODULES_DISABLED_KEY) ||
            g_str_equal (key, GTK_MODULES_ENABLED_KEY)) {
                /* Do nothing, as CsdXsettingsGtk will handle it */
        } else if (g_str_equal (key, XSETTINGS_OVERRIDE_KEY)) {
                override_callback (settings, key, manager);
        } else {
                xft_callback (settings, key, manager);
        }
}

static void
gtk_modules_callback (CsdXSettingsGtk       *gtk,
                      GParamSpec            *spec,
                      CdosSettingsXSettingsManager *manager)
{
        const char *modules = csd_xsettings_gtk_get_modules (manager->priv->gtk);
        int i;

        if (modules == NULL) {
                for (i = 0; manager->priv->managers [i]; ++i) {
                        xsettings_manager_delete_setting (manager->priv->managers [i], "Gtk/Modules");
                }
        } else {
                g_debug ("Setting GTK modules '%s'", modules);
                for (i = 0; manager->priv->managers [i]; ++i) {
                        xsettings_manager_set_string (manager->priv->managers [i],
                                                      "Gtk/Modules",
                                                      modules);
                }
        }

        queue_notify (manager);
}

static void
fontconfig_callback (fontconfig_monitor_handle_t *handle,
                     CdosSettingsXSettingsManager       *manager)
{
        int i;
        int timestamp = time (NULL);


        for (i = 0; manager->priv->managers [i]; i++) {
                xsettings_manager_set_int (manager->priv->managers [i], "Fontconfig/Timestamp", timestamp);
        }
        queue_notify (manager);
}

static gboolean
start_fontconfig_monitor_idle_cb (CdosSettingsXSettingsManager *manager)
{

        manager->priv->fontconfig_handle = fontconfig_monitor_start ((GFunc) fontconfig_callback, manager);


        manager->priv->start_idle_id = 0;

        return FALSE;
}

static void
start_fontconfig_monitor (CdosSettingsXSettingsManager  *manager)
{

        fontconfig_cache_init ();

        manager->priv->start_idle_id = g_idle_add ((GSourceFunc) start_fontconfig_monitor_idle_cb, manager);

}

static void
stop_fontconfig_monitor (CdosSettingsXSettingsManager  *manager)
{
        if (manager->priv->fontconfig_handle) {
                fontconfig_monitor_stop (manager->priv->fontconfig_handle);
                manager->priv->fontconfig_handle = NULL;
        }
}

static void
process_value (CdosSettingsXSettingsManager *manager,
               TranslationEntry      *trans,
               GVariant              *value)
{
        (* trans->translate) (manager, trans, value);
}

static TranslationEntry *
find_translation_entry (GSettings *settings, const char *key)
{
        guint i;
        char *schema;

        g_object_get (settings, "schema-id", &schema, NULL);

        for (i = 0; i < G_N_ELEMENTS (translations); i++) {
                if (g_str_equal (schema, translations[i].gsettings_schema) &&
                    g_str_equal (key, translations[i].gsettings_key)) {
                            g_free (schema);
                        return &translations[i];
                }
        }

        g_free (schema);

        return NULL;
}

static void
xsettings_callback (GSettings             *settings,
                    const char            *key,
                    CdosSettingsXSettingsManager *manager)
{
        TranslationEntry *trans;
        guint             i;
        GVariant         *value;

        if (g_str_equal (key, TEXT_SCALING_FACTOR_KEY) ||
            g_str_equal (key, CURSOR_SIZE_KEY) ||
            g_str_equal (key, "cursor-theme") ||
            g_str_equal (key, FONT_ANTIALIASING_KEY) ||
            g_str_equal (key, FONT_HINTING_KEY) ||
            g_str_equal (key, FONT_RGBA_ORDER_KEY)) {
            xft_callback (NULL, key, manager);
            return;
	}

        trans = find_translation_entry (settings, key);
        if (trans == NULL) {
                return;
        }

        value = g_settings_get_value (settings, key);

        process_value (manager, trans, value);

        g_variant_unref (value);

        for (i = 0; manager->priv->managers [i]; i++) {
                xsettings_manager_set_string (manager->priv->managers [i],
                                              "Net/FallbackIconTheme",
                                              "gnome");
        }
        queue_notify (manager);
}

static void
terminate_cb (void *data)
{
        gboolean *terminated = data;

        if (*terminated) {
                return;
        }

        *terminated = TRUE;
        g_warning ("X Settings Manager is terminating");
        gtk_main_quit ();
}

static gboolean
setup_xsettings_managers (CdosSettingsXSettingsManager *manager)
{
        GdkDisplay *display;
        int         i;
        int         n_screens;
        gboolean    res;

        display = gdk_display_get_default ();
        if (!GDK_IS_X11_DISPLAY (display))
                return FALSE;

        manager->priv->terminated = FALSE;
        n_screens = gdk_display_get_n_screens (display);

        res = xsettings_manager_check_running (gdk_x11_display_get_xdisplay (display),
                                               gdk_screen_get_number (gdk_screen_get_default ()));

        if (res) {
                g_warning ("You can only run one xsettings manager at a time; exiting");
                return FALSE;
        }

        manager->priv->managers = g_new0 (XSettingsManager *, n_screens + 1);

        for (i = 0; i < n_screens; i++) {
                GdkScreen *screen;

                screen = gdk_display_get_screen (display, i);

                manager->priv->managers [i] = xsettings_manager_new (gdk_x11_display_get_xdisplay (display),
                                                                     gdk_screen_get_number (screen),
                                                                     terminate_cb,
                                                                     &manager->priv->terminated);
                if (! manager->priv->managers [i]) {
                        g_warning ("Could not create xsettings manager for screen %d!", i);
                        return FALSE;
                }
        }

        return TRUE;
}

gboolean
cdos_xsettings_manager_start (CdosSettingsXSettingsManager *manager,
                               GError               **error)
{
        GVariant    *overrides;
        guint        i;
        GList       *list, *l;

        if (manager->priv->managers != NULL)
                return TRUE;
        g_debug ("Starting xsettings manager");

        manager->priv->bus = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, error);
        if (manager->priv->bus == NULL)
                return FALSE;

        if (!setup_xsettings_managers (manager)) {
                g_set_error (error, CSD_XSETTINGS_ERROR,
                             CSD_XSETTINGS_ERROR_INIT,
                             "Could not initialize xsettings manager.");
                cdos_xsettings_manager_stop (manager);
                return FALSE;
        }

        manager->priv->settings = g_hash_table_new_full (g_str_hash, g_str_equal,
                                                         NULL, (GDestroyNotify) g_object_unref);

        g_hash_table_insert (manager->priv->settings,
                             MOUSE_SETTINGS_SCHEMA, g_settings_new (MOUSE_SETTINGS_SCHEMA));
        g_hash_table_insert (manager->priv->settings,
                             INTERFACE_SETTINGS_SCHEMA, g_settings_new (INTERFACE_SETTINGS_SCHEMA));
        g_hash_table_insert (manager->priv->settings,
                             SOUND_SETTINGS_SCHEMA, g_settings_new (SOUND_SETTINGS_SCHEMA));
        g_hash_table_insert (manager->priv->settings,
                             XSETTINGS_PLUGIN_SCHEMA, g_settings_new (XSETTINGS_PLUGIN_SCHEMA));
        g_hash_table_insert (manager->priv->settings,
                             PRIVACY_SETTINGS_SCHEMA, g_settings_new (PRIVACY_SETTINGS_SCHEMA));

        for (i = 0; manager->priv->managers[i]; i++)
                set_fixed_settings (manager->priv->managers[i]);
        manager->priv->gnome = csd_xsettings_gnome_new ();

        for (i = 0; i < G_N_ELEMENTS (translations); i++) {
                GVariant *val;
                GSettings *settings;

                settings = g_hash_table_lookup (manager->priv->settings,
                                                translations[i].gsettings_schema);
                if (settings == NULL) {
                        g_warning ("Schemas '%s' has not been setup", translations[i].gsettings_schema);
                        continue;
                }

                val = g_settings_get_value (settings, translations[i].gsettings_key);

                process_value (manager, &translations[i], val);
                g_variant_unref (val);
        }

        list = g_hash_table_get_values (manager->priv->settings);
        for (l = list; l != NULL; l = l->next) {
                g_signal_connect_object (G_OBJECT (l->data), "changed", G_CALLBACK (xsettings_callback), manager, 0);
        }
        g_list_free (list);

        /* Plugin settings (GTK modules and Xft) */
        manager->priv->plugin_settings = g_settings_new (XSETTINGS_PLUGIN_SCHEMA);
        g_signal_connect_object (manager->priv->plugin_settings, "changed", G_CALLBACK (plugin_callback), manager, 0);

        manager->priv->gtk = csd_xsettings_gtk_new ();
        g_signal_connect (G_OBJECT (manager->priv->gtk), "notify::gtk-modules",
                          G_CALLBACK (gtk_modules_callback), manager);
        gtk_modules_callback (manager->priv->gtk, NULL, manager);

        manager->priv->monitors_subscription = g_dbus_connection_signal_subscribe (
                manager->priv->bus, "org.gnome.Mutter.DisplayConfig",
                "org.gnome.Mutter.DisplayConfig", "MonitorsChanged", "/org/gnome/Mutter/DisplayConfig",
                NULL, G_DBUS_SIGNAL_FLAGS_NONE, monitors_changed, manager, NULL);
        update_xft_settings (manager);

        start_fontconfig_monitor (manager);

        overrides = g_settings_get_value (manager->priv->plugin_settings, XSETTINGS_OVERRIDE_KEY);
        for (i = 0; manager->priv->managers[i]; i++) {
                xsettings_manager_set_overrides (manager->priv->managers[i], overrides);
        }

        queue_notify (manager);
        g_variant_unref (overrides);


        return TRUE;
}

void
cdos_xsettings_manager_stop (CdosSettingsXSettingsManager *manager)
{
        CdosSettingsXSettingsManagerPrivate *p = manager->priv;
        int i;

        g_debug ("Stopping xsettings manager");
        g_clear_handle_id (&p->notify_idle_id, g_source_remove);
        if (p->monitors_subscription != 0) {
                g_dbus_connection_signal_unsubscribe (p->bus, p->monitors_subscription);
                p->monitors_subscription = 0;
        }
        g_clear_object (&p->bus);
        g_clear_object (&p->gnome);

        if (p->managers != NULL) {
                for (i = 0; p->managers [i]; ++i)
                        xsettings_manager_destroy (p->managers [i]);

                g_free (p->managers);
                p->managers = NULL;
        }

        if (p->plugin_settings != NULL) {
                g_object_unref (p->plugin_settings);
                p->plugin_settings = NULL;
        }

        stop_fontconfig_monitor (manager);

        if (p->settings != NULL) {
                g_hash_table_destroy (p->settings);
                p->settings = NULL;
        }

        if (p->gtk != NULL) {
                g_object_unref (p->gtk);
                p->gtk = NULL;
        }
}

static GObject *
cdos_xsettings_manager_constructor (GType                  type,
                                     guint                  n_construct_properties,
                                     GObjectConstructParam *construct_properties)
{
        CdosSettingsXSettingsManager      *xsettings_manager;

        xsettings_manager = CDOS_XSETTINGS_MANAGER (G_OBJECT_CLASS (cdos_xsettings_manager_parent_class)->constructor (type,
                                                                                                                  n_construct_properties,
                                                                                                                  construct_properties));

        return G_OBJECT (xsettings_manager);
}

static void
cdos_xsettings_manager_class_init (CdosSettingsXSettingsManagerClass *klass)
{
        GObjectClass *object_class = G_OBJECT_CLASS (klass);

        object_class->constructor = cdos_xsettings_manager_constructor;
        object_class->finalize = cdos_xsettings_manager_finalize;

        g_type_class_add_private (klass, sizeof (CdosSettingsXSettingsManagerPrivate));
}

static void
cdos_xsettings_manager_init (CdosSettingsXSettingsManager *manager)
{
        manager->priv = CDOS_XSETTINGS_MANAGER_GET_PRIVATE (manager);
}

static void
cdos_xsettings_manager_finalize (GObject *object)
{
        CdosSettingsXSettingsManager *xsettings_manager;

        g_return_if_fail (object != NULL);
        g_return_if_fail (CDOS_IS_XSETTINGS_MANAGER (object));

        xsettings_manager = CDOS_XSETTINGS_MANAGER (object);

        g_return_if_fail (xsettings_manager->priv != NULL);

        if (xsettings_manager->priv->start_idle_id != 0) {
                g_source_remove (xsettings_manager->priv->start_idle_id);
                xsettings_manager->priv->start_idle_id = 0;
        }

        cdos_xsettings_manager_stop (xsettings_manager);
        G_OBJECT_CLASS (cdos_xsettings_manager_parent_class)->finalize (object);
}

CdosSettingsXSettingsManager *
cdos_xsettings_manager_new (void)
{
        if (manager_object != NULL) {
                g_object_ref (manager_object);
        } else {
                manager_object = g_object_new (CDOS_TYPE_XSETTINGS_MANAGER, NULL);
                g_object_add_weak_pointer (manager_object,
                                           (gpointer *) &manager_object);
        }

        return CDOS_XSETTINGS_MANAGER (manager_object);
}
