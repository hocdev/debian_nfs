/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "csd-xsettings-gnome.h"

typedef struct {
        GObject parent;
        GPtrArray *settings;
} CsdXSettingsGnome;

typedef GObjectClass CsdXSettingsGnomeClass;

G_DEFINE_TYPE (CsdXSettingsGnome, csd_xsettings_gnome, G_TYPE_OBJECT)

typedef struct {
        const gchar *source;
        const gchar *target;
        const gchar *const *keys;
} SettingsPair;

static const gchar *const keybindings[] = {
        "switch-to-workspace-left", "switch-to-workspace-right",
        "switch-to-workspace-up", "switch-to-workspace-down",
        "switch-applications", "switch-applications-backward", "switch-group",
        "cycle-windows", "show-desktop", "panel-main-menu", "panel-run-file-manager",
        "toggle-maximized", "maximize", "unmaximize", "minimize", "close",
        "begin-move", "begin-resize", NULL
};

static const gchar *const preferences[] = {
        "action-middle-click-titlebar", "action-right-click-titlebar",
        "action-double-click-titlebar", "mouse-button-modifier",
        "resize-with-right-button", "button-layout", "focus-mode", "focus-new-windows",
        "raise-on-click", "auto-raise", "auto-raise-delay", "titlebar-uses-system-font",
        "titlebar-font", "audible-bell", "visual-bell", "visual-bell-type", NULL
};

static const gchar *const touchpad[] = {
        "disable-while-typing", "tap-to-click", "left-handed", "natural-scroll", NULL
};

static const gchar *const appearance[] = {
        "cursor-size", "cursor-theme", "font-name", "monospace-font-name",
        "text-scaling-factor", "scaling-factor", "menubar-detachable",
        "toolbar-detachable", "toolbar-icons-size", "cursor-blink",
        "cursor-blink-time", "cursor-blink-timeout", "icon-theme", "gtk-theme",
        "gtk-key-theme", "gtk-im-status-style", "gtk-im-preedit-style",
        "gtk-im-module", "gtk-color-palette", "gtk-color-scheme",
        "gtk-timeout-repeat", "gtk-timeout-initial", NULL
};

static const gchar *const sound[] = { "event-sounds", "theme-name", NULL };

static const SettingsPair pairs[] = {
        { "org.cdos.desktop.wm.keybindings", "org.gnome.desktop.wm.keybindings", keybindings },
        { "org.cdos.desktop.wm.preferences", "org.gnome.desktop.wm.preferences", preferences },
        { "org.cdos.settings-daemon.peripherals.touchpad", "org.gnome.desktop.peripherals.touchpad", touchpad },
        { "org.cdos.desktop.interface", "org.gnome.desktop.interface", appearance },
        { "org.cdos.desktop.sound", "org.gnome.desktop.sound", sound }
};

static void
mirror_setting (GSettings *source, gchar *key, gpointer data)
{
        const SettingsPair *pair = data;
        g_autoptr(GSettingsSchema) target_schema = NULL;
        g_autoptr(GSettingsSchemaKey) destination_key = NULL;
        g_autoptr(GVariant) value = NULL;
        g_autoptr(GSettings) target = NULL;

        if (!g_strv_contains (pair->keys, key))
                return;

        target_schema = g_settings_schema_source_lookup (g_settings_schema_source_get_default (),
                                                         pair->target, TRUE);
        if (target_schema == NULL || !g_settings_schema_has_key (target_schema, key))
                return;

        destination_key = g_settings_schema_get_key (target_schema, key);
        value = g_settings_get_value (source, key);
        if (!g_settings_schema_key_range_check (destination_key, value))
                return;

        target = g_settings_new_full (target_schema, NULL, NULL);
        if (!g_settings_set_value (target, key, value))
                g_warning ("Update gnome gsettings(key:%s) failed.", key);
}

static void
csd_xsettings_gnome_init (CsdXSettingsGnome *self)
{
        GSettingsSchemaSource *schemas = g_settings_schema_source_get_default ();

        self->settings = g_ptr_array_new_with_free_func (g_object_unref);
        for (guint i = 0; i < G_N_ELEMENTS (pairs); i++) {
                const SettingsPair *pair = &pairs[i];
                g_autoptr(GSettingsSchema) schema = g_settings_schema_source_lookup (schemas, pair->source, TRUE);
                GSettings *settings;

                if (schema == NULL)
                        continue;
                settings = g_settings_new_full (schema, NULL, NULL);
                g_signal_connect (settings, "changed", G_CALLBACK (mirror_setting), (gpointer) pair);
                g_ptr_array_add (self->settings, settings);
        }
}

static void
csd_xsettings_gnome_finalize (GObject *object)
{
        CsdXSettingsGnome *self = (CsdXSettingsGnome *) object;

        g_ptr_array_unref (self->settings);
        G_OBJECT_CLASS (csd_xsettings_gnome_parent_class)->finalize (object);
}

static void
csd_xsettings_gnome_class_init (CsdXSettingsGnomeClass *klass)
{
        G_OBJECT_CLASS (klass)->finalize = csd_xsettings_gnome_finalize;
}

GObject *
csd_xsettings_gnome_new (void)
{
        return g_object_new (csd_xsettings_gnome_get_type (), NULL);
}
