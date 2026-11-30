#include <glib-object.h>
#include <gio/gio.h>

#define FD_TYPE_IDLE_ACTION_SETTINGS (fd_idle_action_settings_get_type())
#define FD_IDLE_ACTION_SETTINGS(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_IDLE_ACTION_SETTINGS, FdIdleActionSettings))
#define FD_IS_IDLE_ACTION_SETTINGS(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_IDLE_ACTION_SETTINGS))

typedef struct {
    GSettings *power_settings;
    GSettings *session_settings;
    gchar *battery_timeout_key;
} FdIdleActionSettingsPrivate;

typedef struct _FdIdleActionSettings {
    GObject parent_instance;
    FdIdleActionSettingsPrivate *priv;
} FdIdleActionSettings;

typedef struct _FdIdleActionSettingsClass {
    GObjectClass parent_class;
} FdIdleActionSettingsClass;

enum {
    SIGNAL_CHANGED,
    LAST_SIGNAL
};

static guint idle_action_signals[LAST_SIGNAL] = { 0 };

GType fd_idle_action_settings_get_type(void);
G_DEFINE_TYPE_WITH_PRIVATE(FdIdleActionSettings, fd_idle_action_settings, G_TYPE_OBJECT)

static const gchar *
timeout_key(FdIdleActionSettings *self, guint action)
{
    switch (action) {
        case 1: return "idle-screensaver-timeout";
        case 2: return "idle-delay";
        case 3: return "sleep-inactive-ac-timeout";
        case 4: return self->priv->battery_timeout_key;
        case 5: return "sleep-display-ac";
        case 6: return "sleep-display-battery";
        default: return NULL;
    }
}

static GSettings *
timeout_settings(FdIdleActionSettings *self, guint action)
{
    return action == 2 ? self->priv->session_settings : self->priv->power_settings;
}

static void
on_settings_changed(GSettings *settings, const gchar *key, gpointer user_data)
{
    FdIdleActionSettings *self = FD_IDLE_ACTION_SETTINGS(user_data);
    for (guint action = 1; action <= 6; action++) {
        if (settings == timeout_settings(self, action) &&
            g_strcmp0(key, timeout_key(self, action)) == 0) {
            g_signal_emit(self, idle_action_signals[SIGNAL_CHANGED], 0, action);
            return;
        }
    }
}

static void
fd_idle_action_settings_dispose(GObject *object)
{
    FdIdleActionSettings *self = FD_IDLE_ACTION_SETTINGS(object);
    g_clear_object(&self->priv->power_settings);
    g_clear_object(&self->priv->session_settings);
    g_clear_pointer(&self->priv->battery_timeout_key, g_free);
    G_OBJECT_CLASS(fd_idle_action_settings_parent_class)->dispose(object);
}

static void
fd_idle_action_settings_init(FdIdleActionSettings *self)
{
    self->priv = fd_idle_action_settings_get_instance_private(self);
    self->priv->power_settings = g_settings_new("org.cdos.settings-daemon.plugins.power");
    self->priv->session_settings = g_settings_new("org.cdos.desktop.session");
    GSettingsSchema *power_schema = NULL;
    g_object_get(self->priv->power_settings, "settings-schema", &power_schema, NULL);
    self->priv->battery_timeout_key = g_strdup(
        g_settings_schema_has_key(power_schema, "sleep-inactive-batter-timeout")
            ? "sleep-inactive-batter-timeout" : "sleep-inactive-battery-timeout");
    g_settings_schema_unref(power_schema);

    if (self->priv->power_settings) {
        g_signal_connect(self->priv->power_settings, "changed", G_CALLBACK(on_settings_changed), self);
    }
    if (self->priv->session_settings) {
        g_signal_connect(self->priv->session_settings, "changed", G_CALLBACK(on_settings_changed), self);
    }
}

static void
fd_idle_action_settings_class_init(FdIdleActionSettingsClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = fd_idle_action_settings_dispose;

    idle_action_signals[SIGNAL_CHANGED] = g_signal_new(
        "changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL,
        G_TYPE_NONE, 1, G_TYPE_UINT);
}

FdIdleActionSettings *
fd_idle_action_settings_new(void)
{
    return g_object_new(FD_TYPE_IDLE_ACTION_SETTINGS, NULL);
}

guint
fd_idle_action_settings_get_timeout(FdIdleActionSettings *settings, guint action)
{
    g_return_val_if_fail(FD_IS_IDLE_ACTION_SETTINGS(settings), 0);
    const gchar *key = timeout_key(settings, action);
    if (!key)
        return 0;

    g_autoptr(GVariant) value = g_settings_get_value(timeout_settings(settings, action), key);
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_INT32))
        return (guint) MAX(0, g_variant_get_int32(value));
    return g_variant_get_uint32(value);
}

gboolean
fd_idle_action_settings_set_timeout(FdIdleActionSettings *settings, guint action, guint timeout)
{
    g_return_val_if_fail(FD_IS_IDLE_ACTION_SETTINGS(settings), FALSE);
    const gchar *key = timeout_key(settings, action);
    if (!key)
        return FALSE;

    GSettings *target = timeout_settings(settings, action);
    g_autoptr(GVariant) value = g_settings_get_value(target, key);
    gboolean written;
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_INT32)) {
        if (timeout > G_MAXINT32)
            return FALSE;
        written = g_settings_set_int(target, key, (gint) timeout);
    } else {
        written = g_settings_set_uint(target, key, timeout);
    }
    g_settings_sync();
    return written;
}
