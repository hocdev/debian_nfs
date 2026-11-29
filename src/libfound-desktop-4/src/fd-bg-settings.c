#include <glib-object.h>
#include <gio/gio.h>
#include <stdlib.h>
#include <string.h>

#define FD_TYPE_BG_SETTINGS (fd_bg_settings_get_type())
#define FD_BG_SETTINGS(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_BG_SETTINGS, FdBgSettings))
#define FD_IS_BG_SETTINGS(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_BG_SETTINGS))

typedef struct _FdBgSettings {
    GObject parent_instance;
    GSettings *settings;
    GFileMonitor *monitor;
    GKeyFile *keyfile;
    gchar *config_path;
    gchar *theme_name;
    gchar *image_file;
    gchar *primary_color;
    gchar *secondary_color;
    gint image_style;
    gint color_shading_type;
    gint image_opacity;
    gint delay;
    gboolean global_mode;
} FdBgSettings;

typedef struct _FdBgSettingsClass {
    GObjectClass parent_class;
} FdBgSettingsClass;

enum {
    SIGNAL_CHANGED,
    LAST_SIGNAL
};

static guint bg_settings_signals[LAST_SIGNAL] = { 0 };

GType fd_bg_settings_get_type(void);
G_DEFINE_TYPE(FdBgSettings, fd_bg_settings, G_TYPE_OBJECT)

static gint
style_str_to_enum(const gchar *s)
{
    if (g_strcmp0(s, "none") == 0) return 0;
    if (g_strcmp0(s, "wallpaper") == 0) return 1;
    if (g_strcmp0(s, "centered") == 0) return 2;
    if (g_strcmp0(s, "scaled") == 0) return 3;
    if (g_strcmp0(s, "stretched") == 0) return 4;
    if (g_strcmp0(s, "zoom") == 0) return 5;
    if (g_strcmp0(s, "spanned") == 0) return 6;
    return 5;
}

static const gchar *
style_enum_to_str(gint v)
{
    switch (v) {
        case 0: return "none";
        case 1: return "wallpaper";
        case 2: return "centered";
        case 3: return "scaled";
        case 4: return "stretched";
        case 5: return "zoom";
        case 6: return "spanned";
        default: return "zoom";
    }
}

static gint
shading_str_to_enum(const gchar *s)
{
    if (g_strcmp0(s, "solid") == 0) return 0;
    if (g_strcmp0(s, "horizontal") == 0) return 1;
    if (g_strcmp0(s, "vertical") == 0) return 2;
    return 0;
}

static const gchar *
shading_enum_to_str(gint v)
{
    switch (v) {
        case 0: return "solid";
        case 1: return "horizontal";
        case 2: return "vertical";
        default: return "solid";
    }
}

static void
reload_from_gsettings(FdBgSettings *self)
{
    if (!self->settings)
        return;

    g_free(self->image_file);
    self->image_file = g_settings_get_string(self->settings, "picture-uri");

    gchar *opts = g_settings_get_string(self->settings, "picture-options");
    self->image_style = style_str_to_enum(opts);
    g_free(opts);

    gchar *shading = g_settings_get_string(self->settings, "color-shading-type");
    self->color_shading_type = shading_str_to_enum(shading);
    g_free(shading);

    g_free(self->primary_color);
    self->primary_color = g_settings_get_string(self->settings, "primary-color");

    g_free(self->secondary_color);
    self->secondary_color = g_settings_get_string(self->settings, "secondary-color");

    self->image_opacity = g_settings_get_int(self->settings, "picture-opacity");
    self->delay = g_settings_get_int(self->settings, "delay");
}

static void
on_gsettings_changed(GSettings *settings G_GNUC_UNUSED, const gchar *key, gpointer user_data)
{
    FdBgSettings *self = FD_BG_SETTINGS(user_data);
    g_log("FoundDesktop", G_LOG_LEVEL_DEBUG, "Background settings changed:%s", key);
    reload_from_gsettings(self);
    g_signal_emit(self, bg_settings_signals[SIGNAL_CHANGED], 0);
}

static void
on_file_changed(GFileMonitor *mon G_GNUC_UNUSED,
                GFile *file G_GNUC_UNUSED,
                GFile *other G_GNUC_UNUSED,
                GFileMonitorEvent event_type,
                gpointer user_data)
{
    if (event_type == G_FILE_MONITOR_EVENT_CHANGED ||
        event_type == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT) {
        FdBgSettings *self = FD_BG_SETTINGS(user_data);
        reload_from_gsettings(self);
        g_signal_emit(self, bg_settings_signals[SIGNAL_CHANGED], 0);
    }
}

static void
fd_bg_settings_dispose(GObject *object)
{
    FdBgSettings *self = FD_BG_SETTINGS(object);
    g_clear_object(&self->settings);
    g_clear_object(&self->monitor);
    if (self->keyfile) {
        g_key_file_unref(self->keyfile);
        self->keyfile = NULL;
    }
    G_OBJECT_CLASS(fd_bg_settings_parent_class)->dispose(object);
}

static void
fd_bg_settings_finalize(GObject *object)
{
    FdBgSettings *self = FD_BG_SETTINGS(object);
    g_free(self->config_path);
    g_free(self->theme_name);
    g_free(self->image_file);
    g_free(self->primary_color);
    g_free(self->secondary_color);
    G_OBJECT_CLASS(fd_bg_settings_parent_class)->finalize(object);
}

static void
fd_bg_settings_init(FdBgSettings *self)
{
    self->keyfile = g_key_file_new();
    self->theme_name = g_strdup("default");
    self->global_mode = TRUE;
    self->image_opacity = 100;
}

static void
fd_bg_settings_class_init(FdBgSettingsClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = fd_bg_settings_dispose;
    object_class->finalize = fd_bg_settings_finalize;

    bg_settings_signals[SIGNAL_CHANGED] = g_signal_new(
        "changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL,
        G_TYPE_NONE, 0);
}

FdBgSettings *
fd_bg_settings_new(const gchar *schema_id, const gchar *config_path)
{
    FdBgSettings *self = g_object_new(FD_TYPE_BG_SETTINGS, NULL);
    self->settings = g_settings_new(schema_id ? schema_id : "org.cdos.desktop.background");
    if (self->settings) {
        g_signal_connect(self->settings, "changed", G_CALLBACK(on_gsettings_changed), self);
    }
    if (config_path) {
        self->config_path = g_strdup(config_path);
        GFile *f = g_file_new_for_path(config_path);
        GError *error = NULL;
        self->monitor = g_file_monitor_file(f, G_FILE_MONITOR_NONE, NULL, &error);
        if (!self->monitor) {
            g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Create config file monitor failed: %s",
                  error ? error->message : "unknown");
            g_clear_error(&error);
        } else {
            g_signal_connect(self->monitor, "changed", G_CALLBACK(on_file_changed), self);
        }
        g_object_unref(f);
    }
    reload_from_gsettings(self);
    return self;
}

gboolean
fd_bg_settings_is_global_mode(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), TRUE);
    return self->global_mode;
}

void
fd_bg_settings_use_global_mode(FdBgSettings *self, gboolean global_mode)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    self->global_mode = global_mode;
}

gboolean
fd_bg_settings_save_config_file(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), FALSE);
    if (!self->config_path || !self->keyfile)
        return FALSE;
    GError *error = NULL;
    if (!g_key_file_save_to_file(self->keyfile, self->config_path, &error)) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Save background settings failed: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return FALSE;
    }
    return TRUE;
}

gchar *
fd_bg_settings_get_theme_name(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), NULL);
    return g_strdup(self->theme_name);
}

void
fd_bg_settings_set_theme_name(FdBgSettings *self, const gchar *name)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    g_free(self->theme_name);
    self->theme_name = g_strdup(name ? name : "default");
}

gchar *
fd_bg_settings_get_image_file(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), NULL);
    return g_strdup(self->image_file);
}

void
fd_bg_settings_set_image_file(FdBgSettings *self, const gchar *filename)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    g_free(self->image_file);
    self->image_file = g_strdup(filename);
    if (self->settings && filename)
        g_settings_set_string(self->settings, "picture-uri", filename);
}

void
fd_bg_settings_reset_image_file(FdBgSettings *self)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    if (self->settings)
        g_settings_reset(self->settings, "picture-uri");
}

gint
fd_bg_settings_get_image_style(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), 5);
    return self->image_style;
}

void
fd_bg_settings_set_image_style(FdBgSettings *self, gint style)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    self->image_style = style;
    if (self->settings)
        g_settings_set_string(self->settings, "picture-options", style_enum_to_str(style));
}

gint
fd_bg_settings_get_image_opacity(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), 100);
    return self->image_opacity;
}

void
fd_bg_settings_set_image_opacity(FdBgSettings *self, gint opacity)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    self->image_opacity = opacity;
    if (self->settings)
        g_settings_set_int(self->settings, "picture-opacity", opacity);
}

gint
fd_bg_settings_get_delay(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), 0);
    return self->delay;
}

void
fd_bg_settings_set_delay(FdBgSettings *self, gint delay)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    self->delay = delay;
    if (self->settings)
        g_settings_set_int(self->settings, "delay", delay);
}

gint
fd_bg_settings_get_color_shading_type(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), 0);
    return self->color_shading_type;
}

void
fd_bg_settings_set_color_shading_type(FdBgSettings *self, gint shading)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    self->color_shading_type = shading;
    if (self->settings)
        g_settings_set_string(self->settings, "color-shading-type", shading_enum_to_str(shading));
}

gchar *
fd_bg_settings_get_primary_color(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), NULL);
    return g_strdup(self->primary_color);
}

void
fd_bg_settings_set_primary_color(FdBgSettings *self, const gchar *color)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    g_free(self->primary_color);
    self->primary_color = g_strdup(color);
    if (self->settings && color)
        g_settings_set_string(self->settings, "primary-color", color);
}

gchar *
fd_bg_settings_get_secondary_color(FdBgSettings *self)
{
    g_return_val_if_fail(FD_IS_BG_SETTINGS(self), NULL);
    return g_strdup(self->secondary_color);
}

void
fd_bg_settings_set_secondary_color(FdBgSettings *self, const gchar *color)
{
    g_return_if_fail(FD_IS_BG_SETTINGS(self));
    g_free(self->secondary_color);
    self->secondary_color = g_strdup(color);
    if (self->settings && color)
        g_settings_set_string(self->settings, "secondary-color", color);
}
