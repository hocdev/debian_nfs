#include <glib-object.h>
#include <gio/gio.h>
#include <string.h>

#define FD_TYPE_LOGIN (fd_login_get_type())
#define FD_LOGIN(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_LOGIN, FdLogin))
#define FD_IS_LOGIN(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_LOGIN))

typedef struct _FdLogin {
    GObject parent_instance;
    GDBusProxy *proxy;
} FdLogin;

typedef struct _FdLoginClass {
    GObjectClass parent_class;
} FdLoginClass;

enum {
    SIGNAL_CHANGED,
    SIGNAL_PREPARE_FOR_SLEEP,
    SIGNAL_PREPARE_FOR_SHUTDOWN,
    LAST_SIGNAL
};

static guint login_signals[LAST_SIGNAL] = { 0 };

GType fd_login_get_type(void);
G_DEFINE_TYPE(FdLogin, fd_login, G_TYPE_OBJECT)

static void
on_login1_signal(GDBusProxy *proxy G_GNUC_UNUSED,
                 const gchar *sender_name G_GNUC_UNUSED,
                 const gchar *signal_name,
                 GVariant *parameters,
                 gpointer user_data)
{
    FdLogin *self = FD_LOGIN(user_data);
    g_log("FoundDesktop", G_LOG_LEVEL_DEBUG, "Recieved signal from login1 proxy: %s", signal_name);
    if (g_strcmp0(signal_name, "PrepareForShutdown") == 0) {
        gboolean active = FALSE;
        g_variant_get(parameters, "(b)", &active);
        g_signal_emit(self, login_signals[SIGNAL_PREPARE_FOR_SHUTDOWN], 0, active);
    } else if (g_strcmp0(signal_name, "PrepareForSleep") == 0) {
        gboolean active = FALSE;
        g_variant_get(parameters, "(b)", &active);
        g_signal_emit(self, login_signals[SIGNAL_PREPARE_FOR_SLEEP], 0, active);
    }
}

static void
on_login_owner_changed(GDBusProxy *proxy G_GNUC_UNUSED,
                       GParamSpec *property G_GNUC_UNUSED,
                       FdLogin *self)
{
    g_signal_emit(self, login_signals[SIGNAL_CHANGED], 0);
}

static void
fd_login_dispose(GObject *object)
{
    FdLogin *self = FD_LOGIN(object);
    g_clear_object(&self->proxy);
    G_OBJECT_CLASS(fd_login_parent_class)->dispose(object);
}

static void
fd_login_init(FdLogin *self)
{
    GError *error = NULL;
    self->proxy = g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SYSTEM,
        G_DBUS_PROXY_FLAGS_NONE,
        NULL,
        "org.freedesktop.login1",
        "/org/freedesktop/login1",
        "org.freedesktop.login1.Manager",
        NULL,
        &error);
    if (!self->proxy) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Connect systemd login1 failed: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return;
    }
    g_signal_connect(self->proxy, "g-signal", G_CALLBACK(on_login1_signal), self);
    g_signal_connect(self->proxy, "notify::g-name-owner", G_CALLBACK(on_login_owner_changed), self);
}

static void
fd_login_class_init(FdLoginClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = fd_login_dispose;

    login_signals[SIGNAL_CHANGED] = g_signal_new(
        "changed", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0);

    login_signals[SIGNAL_PREPARE_FOR_SLEEP] = g_signal_new(
        "prepare-for-sleep",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL,
        G_TYPE_NONE, 1, G_TYPE_BOOLEAN);

    login_signals[SIGNAL_PREPARE_FOR_SHUTDOWN] = g_signal_new(
        "prepare-for-shutdown",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL,
        G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
}

FdLogin *
fd_login_get_default(void)
{
    static FdLogin *instance = NULL;
    if (instance == NULL)
        instance = g_object_new(FD_TYPE_LOGIN, NULL);
    return instance;
}

static gboolean
fd_login_can_sleep_state(FdLogin *self, const gchar *state)
{
    g_return_val_if_fail(FD_IS_LOGIN(self), FALSE);

    if (self->proxy) {
        const gchar *method = (g_strcmp0(state, "S4") == 0) ? "CanHibernate" : "CanSuspend";
        GError *error = NULL;
        GVariant *res = g_dbus_proxy_call_sync(self->proxy, method, NULL,
                                                G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
        if (res) {
            const gchar *answer = NULL;
            g_variant_get(res, "(&s)", &answer);
            gboolean ok = (g_strcmp0(answer, "yes") == 0 || g_strcmp0(answer, "challenge") == 0);
            g_variant_unref(res);
            return ok;
        }
        g_clear_error(&error);
    }

    gchar *contents = NULL;
    gboolean supported = FALSE;
    if (g_file_get_contents("/sys/power/state", &contents, NULL, NULL)) {
        if (g_strcmp0(state, "S3") == 0) {
            supported = (strstr(contents, "mem") != NULL);
        } else if (g_strcmp0(state, "S4") == 0) {
            supported = (strstr(contents, "disk") != NULL);
        }
        g_free(contents);
    }
    return supported;
}

gboolean
fd_login_can_suspend(FdLogin *self)
{
    g_return_val_if_fail(FD_IS_LOGIN(self), FALSE);
    return fd_login_can_sleep_state(self, "S3");
}

gboolean
fd_login_can_hibernate(FdLogin *self)
{
    g_return_val_if_fail(FD_IS_LOGIN(self), FALSE);
    return fd_login_can_sleep_state(self, "S4");
}

void
fd_login_suspend(FdLogin *self, gboolean interactive)
{
    g_return_if_fail(FD_IS_LOGIN(self));
    if (!self->proxy)
        return;
    g_dbus_proxy_call(self->proxy, "Suspend", g_variant_new("(b)", interactive),
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

void
fd_login_hibernate(FdLogin *self, gboolean interactive)
{
    g_return_if_fail(FD_IS_LOGIN(self));
    if (!self->proxy)
        return;
    g_dbus_proxy_call(self->proxy, "Hibernate", g_variant_new("(b)", interactive),
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}
