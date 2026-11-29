#include <glib-object.h>
#include <gio/gio.h>

#define FD_TYPE_IDLE_ACTION_SETTINGS (fd_idle_action_settings_get_type())
#define FD_IDLE_ACTION_SETTINGS(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_IDLE_ACTION_SETTINGS, FdIdleActionSettings))
#define FD_IS_IDLE_ACTION_SETTINGS(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_IDLE_ACTION_SETTINGS))

typedef struct _FdIdleActionSettings {
    GObject parent_instance;
    GSettings *power_settings;
    GSettings *session_settings;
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
G_DEFINE_TYPE(FdIdleActionSettings, fd_idle_action_settings, G_TYPE_OBJECT)

static void
on_settings_changed(GSettings *settings, const gchar *key, gpointer user_data)
{
    FdIdleActionSettings *self = FD_IDLE_ACTION_SETTINGS(user_data);
    gint action = -1;
    if (g_strcmp0(key, "idle-delay") == 0)
        action = 0;
    else if (g_strcmp0(key, "sleep-inactive-ac-timeout") == 0)
        action = 1;
    else if (g_strcmp0(key, "sleep-inactive-batter-timeout") == 0)
        action = 2;
    else if (g_strcmp0(key, "sleep-display-ac") == 0)
        action = 3;
    else if (g_strcmp0(key, "sleep-display-battery") == 0)
        action = 4;
    else if (g_strcmp0(key, "idle-screensaver-timeout") == 0)
        action = 5;

    if (action >= 0) {
        guint timeout = g_settings_get_uint(settings, key);
        gchar *schema_id = NULL;
        g_object_get(settings, "schema-id", &schema_id, NULL);
        g_log("FoundDesktop", G_LOG_LEVEL_DEBUG,
              "Fd idle action settings(%s) changed, new timeout: %d",
              schema_id ? schema_id : "", (gint)timeout);
        g_free(schema_id);
        g_signal_emit(self, idle_action_signals[SIGNAL_CHANGED], 0, action, timeout);
    }
}

static void
fd_idle_action_settings_dispose(GObject *object)
{
    FdIdleActionSettings *self = FD_IDLE_ACTION_SETTINGS(object);
    g_clear_object(&self->power_settings);
    g_clear_object(&self->session_settings);
    G_OBJECT_CLASS(fd_idle_action_settings_parent_class)->dispose(object);
}

static void
fd_idle_action_settings_init(FdIdleActionSettings *self)
{
    self->power_settings = g_settings_new("org.cdos.settings-daemon.plugins.power");
    self->session_settings = g_settings_new("org.cdos.desktop.session");
    if (self->power_settings) {
        g_signal_connect(self->power_settings, "changed", G_CALLBACK(on_settings_changed), self);
    }
    if (self->session_settings) {
        g_signal_connect(self->session_settings, "changed", G_CALLBACK(on_settings_changed), self);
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
        G_TYPE_NONE, 2, G_TYPE_INT, G_TYPE_UINT);
}

FdIdleActionSettings *
fd_idle_action_settings_new(void)
{
    return g_object_new(FD_TYPE_IDLE_ACTION_SETTINGS, NULL);
}

guint
fd_idle_action_settings_get_timeout(FdIdleActionSettings *settings, gint action)
{
    g_return_val_if_fail(FD_IS_IDLE_ACTION_SETTINGS(settings), 0);
    switch (action) {
        case 0: return g_settings_get_uint(settings->session_settings, "idle-delay");
        case 1: return g_settings_get_uint(settings->power_settings, "sleep-inactive-ac-timeout");
        case 2: return g_settings_get_uint(settings->power_settings, "sleep-inactive-batter-timeout");
        case 3: return g_settings_get_uint(settings->power_settings, "sleep-display-ac");
        case 4: return g_settings_get_uint(settings->power_settings, "sleep-display-battery");
        case 5: return g_settings_get_uint(settings->session_settings, "idle-screensaver-timeout");
        default: return 0;
    }
}

void
fd_idle_action_settings_set_timeout(FdIdleActionSettings *settings, gint action, guint timeout)
{
    g_return_if_fail(FD_IS_IDLE_ACTION_SETTINGS(settings));
    switch (action) {
        case 0: g_settings_set_uint(settings->session_settings, "idle-delay", timeout); break;
        case 1: g_settings_set_uint(settings->power_settings, "sleep-inactive-ac-timeout", timeout); break;
        case 2: g_settings_set_uint(settings->power_settings, "sleep-inactive-batter-timeout", timeout); break;
        case 3: g_settings_set_uint(settings->power_settings, "sleep-display-ac", timeout); break;
        case 4: g_settings_set_uint(settings->power_settings, "sleep-display-battery", timeout); break;
        case 5: g_settings_set_uint(settings->session_settings, "idle-screensaver-timeout", timeout); break;
        default: break;
    }
}
