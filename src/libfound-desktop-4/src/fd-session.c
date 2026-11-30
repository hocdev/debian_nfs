#include <glib-object.h>
#include <gio/gio.h>

#define FD_TYPE_SESSION_INHIBITOR (fd_session_inhibitor_get_type())
#define FD_SESSION_INHIBITOR(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_SESSION_INHIBITOR, FdSessionInhibitor))
#define FD_IS_SESSION_INHIBITOR(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_SESSION_INHIBITOR))

#define FD_TYPE_SESSION_PRESENCE (fd_session_presence_get_type())
#define FD_SESSION_PRESENCE(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_SESSION_PRESENCE, FdSessionPresence))
#define FD_IS_SESSION_PRESENCE(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_SESSION_PRESENCE))

#define FD_TYPE_SESSION (fd_session_get_type())
#define FD_SESSION(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_SESSION, FdSession))
#define FD_IS_SESSION(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_SESSION))

/* ---------------- FdSessionInhibitor ---------------- */
typedef struct _FdSessionInhibitor {
    GObject parent_instance;
    GDBusProxy *proxy;
} FdSessionInhibitor;

typedef struct _FdSessionInhibitorClass {
    GObjectClass parent_class;
} FdSessionInhibitorClass;

GType fd_session_inhibitor_get_type(void);
G_DEFINE_TYPE(FdSessionInhibitor, fd_session_inhibitor, G_TYPE_OBJECT)

static void
fd_session_inhibitor_dispose(GObject *object)
{
    FdSessionInhibitor *self = FD_SESSION_INHIBITOR(object);
    g_clear_object(&self->proxy);
    G_OBJECT_CLASS(fd_session_inhibitor_parent_class)->dispose(object);
}

static void
fd_session_inhibitor_init(FdSessionInhibitor *self G_GNUC_UNUSED)
{
}

static void
fd_session_inhibitor_class_init(FdSessionInhibitorClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = fd_session_inhibitor_dispose;
}

FdSessionInhibitor *
fd_session_inhibitor_new(const gchar *object_path)
{
    g_return_val_if_fail(g_variant_is_object_path(object_path), NULL);
    FdSessionInhibitor *self = g_object_new(FD_TYPE_SESSION_INHIBITOR, NULL);
    GError *error = NULL;
    self->proxy = g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SESSION,
        G_DBUS_PROXY_FLAGS_NONE,
        NULL,
        "org.gnome.SessionManager",
        object_path,
        "org.gnome.SessionManager.Inhibitor",
        NULL,
        &error);
    if (!self->proxy) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Create inhibitor dbus proxy failed: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        g_object_unref(self);
        return NULL;
    }
    return self;
}

gchar *
fd_session_inhibitor_get_app_id(FdSessionInhibitor *inhibitor)
{
    g_return_val_if_fail(FD_IS_SESSION_INHIBITOR(inhibitor), NULL);
    if (!inhibitor->proxy)
        return NULL;
    GError *error = NULL;
    GVariant *res = g_dbus_proxy_call_sync(inhibitor->proxy, "GetAppId", NULL,
                                            G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Session inhibitor get app id failed:%s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return NULL;
    }
    gchar *app_id = NULL;
    g_variant_get(res, "(s)", &app_id);
    g_variant_unref(res);
    return app_id;
}

gchar *
fd_session_inhibitor_get_reason(FdSessionInhibitor *inhibitor)
{
    g_return_val_if_fail(FD_IS_SESSION_INHIBITOR(inhibitor), NULL);
    if (!inhibitor->proxy)
        return NULL;
    GError *error = NULL;
    GVariant *res = g_dbus_proxy_call_sync(inhibitor->proxy, "GetReason", NULL,
                                            G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Session inhibitor get reason failed:%s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return NULL;
    }
    gchar *reason = NULL;
    g_variant_get(res, "(s)", &reason);
    g_variant_unref(res);
    return reason;
}

/* ---------------- FdSessionPresence ---------------- */
typedef struct _FdSessionPresence {
    GObject parent_instance;
    GDBusProxy *proxy;
    guint status;
} FdSessionPresence;

typedef struct _FdSessionPresenceClass {
    GObjectClass parent_class;
} FdSessionPresenceClass;

enum {
    PRESENCE_STATUS_CHANGED,
    PRESENCE_LAST_SIGNAL
};

static guint presence_signals[PRESENCE_LAST_SIGNAL] = { 0 };

GType fd_session_presence_get_type(void);
G_DEFINE_TYPE(FdSessionPresence, fd_session_presence, G_TYPE_OBJECT)

static void
on_presence_signal(GDBusProxy *proxy G_GNUC_UNUSED,
                   const gchar *sender G_GNUC_UNUSED,
                   const gchar *signal_name,
                   GVariant *parameters,
                   gpointer user_data)
{
    FdSessionPresence *self = FD_SESSION_PRESENCE(user_data);
    g_log("FoundDesktop", G_LOG_LEVEL_DEBUG, "Recieved signal from presence proxy: %s", signal_name);
    if (g_strcmp0(signal_name, "StatusChanged") == 0) {
        guint status = 0;
        g_variant_get(parameters, "(u)", &status);
        self->status = status;
        g_signal_emit(self, presence_signals[PRESENCE_STATUS_CHANGED], 0, status);
    }
}

static void
fd_session_presence_dispose(GObject *object)
{
    FdSessionPresence *self = FD_SESSION_PRESENCE(object);
    g_clear_object(&self->proxy);
    G_OBJECT_CLASS(fd_session_presence_parent_class)->dispose(object);
}

static void
fd_session_presence_init(FdSessionPresence *self)
{
    GError *error = NULL;
    self->proxy = g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SESSION,
        G_DBUS_PROXY_FLAGS_NONE,
        NULL,
        "org.gnome.SessionManager",
        "/org/gnome/SessionManager/Presence",
        "org.gnome.SessionManager.Presence",
        NULL,
        &error);
    if (!self->proxy) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING,
              "Couldn't get org.gnome.SessionManager.Presence proxy: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return;
    }
    GVariant *v = g_dbus_proxy_get_cached_property(self->proxy, "status");
    if (v) {
        self->status = g_variant_get_uint32(v);
        g_variant_unref(v);
    }
    g_signal_connect(self->proxy, "g-signal", G_CALLBACK(on_presence_signal), self);
}

static void
fd_session_presence_class_init(FdSessionPresenceClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = fd_session_presence_dispose;
    presence_signals[PRESENCE_STATUS_CHANGED] = g_signal_new(
        "status-changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL,
        G_TYPE_NONE, 1, G_TYPE_UINT);
}

FdSessionPresence *
fd_session_presence_get_default(void)
{
    static FdSessionPresence *instance = NULL;
    if (instance == NULL) {
        instance = g_object_new(FD_TYPE_SESSION_PRESENCE, NULL);
    } else {
        g_object_ref(instance);
    }
    return instance;
}

guint
fd_session_presence_get_status(FdSessionPresence *presence)
{
    g_return_val_if_fail(FD_IS_SESSION_PRESENCE(presence), 0);
    return presence->status;
}

void
fd_session_presence_set_status(FdSessionPresence *presence, guint status)
{
    g_return_if_fail(FD_IS_SESSION_PRESENCE(presence));
    if (!presence->proxy)
        return;
    GError *error = NULL;
    GVariant *res = g_dbus_proxy_call_sync(presence->proxy, "SetStatus",
                                            g_variant_new("(u)", status),
                                            G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Called %s method failed: %s",
              g_dbus_proxy_get_interface_name(presence->proxy),
              error ? error->message : "unknown");
        g_clear_error(&error);
        return;
    }
    g_variant_unref(res);
    presence->status = status;
    g_dbus_proxy_set_cached_property(presence->proxy, "status", g_variant_new_uint32(status));
}

/* ---------------- FdSession ---------------- */
typedef struct _FdSession {
    GObject parent_instance;
    GDBusProxy *proxy;
    gboolean is_active;
    guint inhibited_actions;
} FdSession;

typedef struct _FdSessionClass {
    GObjectClass parent_class;
} FdSessionClass;

enum {
    SESSION_ACTIVE_CHANGED,
    SESSION_INHIBITED_ACTIONS_CHANGED,
    SESSION_OVER,
    SESSION_RUNNING,
    SESSION_LAST_SIGNAL
};

static guint session_signals[SESSION_LAST_SIGNAL] = { 0 };

GType fd_session_get_type(void);
G_DEFINE_TYPE(FdSession, fd_session, G_TYPE_OBJECT)

static void
on_session_props_changed(GDBusProxy *proxy G_GNUC_UNUSED,
                         GVariant *changed_properties,
                         GStrv invalidated G_GNUC_UNUSED,
                         gpointer user_data)
{
    FdSession *self = FD_SESSION(user_data);
    GVariantIter iter;
    const gchar *key;
    GVariant *val;
    g_variant_iter_init(&iter, changed_properties);
    while (g_variant_iter_loop(&iter, "{&sv}", &key, &val)) {
        if (g_strcmp0(key, "SessionIsActive") == 0) {
            self->is_active = g_variant_get_boolean(val);
            g_signal_emit(self, session_signals[SESSION_ACTIVE_CHANGED], 0, self->is_active);
        } else if (g_strcmp0(key, "InhibitedActions") == 0) {
            self->inhibited_actions = g_variant_get_uint32(val);
            g_signal_emit(self, session_signals[SESSION_INHIBITED_ACTIONS_CHANGED], 0, self->inhibited_actions);
        }
    }
}

static void
on_session_signal(GDBusProxy *proxy G_GNUC_UNUSED,
                  const gchar *sender G_GNUC_UNUSED,
                  const gchar *signal_name,
                  GVariant *parameters G_GNUC_UNUSED,
                  gpointer user_data)
{
    FdSession *self = FD_SESSION(user_data);
    if (g_strcmp0(signal_name, "SessionOver") == 0) {
        g_signal_emit(self, session_signals[SESSION_OVER], 0);
    } else if (g_strcmp0(signal_name, "SessionRunning") == 0) {
        g_signal_emit(self, session_signals[SESSION_RUNNING], 0);
    }
}

static void
fd_session_dispose(GObject *object)
{
    FdSession *self = FD_SESSION(object);
    g_clear_object(&self->proxy);
    G_OBJECT_CLASS(fd_session_parent_class)->dispose(object);
}

static void
fd_session_init(FdSession *self)
{
    GError *error = NULL;
    self->proxy = g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SESSION,
        G_DBUS_PROXY_FLAGS_NONE,
        NULL,
        "org.gnome.SessionManager",
        "/org/gnome/SessionManager",
        "org.gnome.SessionManager",
        NULL,
        &error);
    if (!self->proxy) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Connect session manager failed: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return;
    }
    GVariant *v = g_dbus_proxy_get_cached_property(self->proxy, "SessionIsActive");
    if (v) {
        self->is_active = g_variant_get_boolean(v);
        g_variant_unref(v);
    }
    v = g_dbus_proxy_get_cached_property(self->proxy, "InhibitedActions");
    if (v) {
        self->inhibited_actions = g_variant_get_uint32(v);
        g_variant_unref(v);
    }
    g_signal_connect(self->proxy, "g-properties-changed", G_CALLBACK(on_session_props_changed), self);
    g_signal_connect(self->proxy, "g-signal", G_CALLBACK(on_session_signal), self);
}

static void
fd_session_class_init(FdSessionClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = fd_session_dispose;

    session_signals[SESSION_ACTIVE_CHANGED] = g_signal_new(
        "active-changed", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_UINT);
    session_signals[SESSION_INHIBITED_ACTIONS_CHANGED] = g_signal_new(
        "inhibited-actions-changed", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_UINT);
    session_signals[SESSION_OVER] = g_signal_new(
        "session-over", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0);
    session_signals[SESSION_RUNNING] = g_signal_new(
        "session-running", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

FdSession *
fd_session_get_default(void)
{
    static FdSession *instance = NULL;
    if (instance == NULL)
        instance = g_object_new(FD_TYPE_SESSION, NULL);
    return instance;
}

gboolean
fd_session_is_active(FdSession *session)
{
    g_return_val_if_fail(FD_IS_SESSION(session), FALSE);
    return session->is_active;
}

gboolean
fd_session_is_running(FdSession *session)
{
    g_return_val_if_fail(FD_IS_SESSION(session), FALSE);
    if (!session->proxy)
        return FALSE;
    GError *error = NULL;
    GVariant *res = g_dbus_proxy_call_sync(session->proxy, "IsSessionRunning", NULL,
                                            G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Called session dbus method failed: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return FALSE;
    }
    gboolean running = FALSE;
    g_variant_get(res, "(b)", &running);
    g_variant_unref(res);
    return running;
}

gchar *
fd_session_get_session_name(FdSession *session)
{
    g_return_val_if_fail(FD_IS_SESSION(session), NULL);
    if (!session->proxy)
        return NULL;
    GVariant *v = g_dbus_proxy_get_cached_property(session->proxy, "SessionName");
    if (!v)
        return NULL;
    gchar *name = g_strdup(g_variant_get_string(v, NULL));
    g_variant_unref(v);
    return name;
}

void
fd_session_logout(FdSession *session, guint mode)
{
    g_return_if_fail(FD_IS_SESSION(session));
    if (!session->proxy)
        return;
    g_dbus_proxy_call(session->proxy, "Logout", g_variant_new("(u)", mode),
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

void
fd_session_shutdown(FdSession *session)
{
    g_return_if_fail(FD_IS_SESSION(session));
    if (!session->proxy)
        return;
    g_dbus_proxy_call(session->proxy, "Shutdown", NULL,
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

void
fd_session_reboot(FdSession *session)
{
    g_return_if_fail(FD_IS_SESSION(session));
    if (!session->proxy)
        return;
    g_dbus_proxy_call(session->proxy, "Reboot", NULL,
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

gboolean
fd_session_can_shutdown(FdSession *session)
{
    g_return_val_if_fail(FD_IS_SESSION(session), FALSE);
    if (!session->proxy)
        return FALSE;
    GError *error = NULL;
    GVariant *res = g_dbus_proxy_call_sync(session->proxy, "CanShutdown", NULL,
                                            G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Called session dbus method failed: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return FALSE;
    }
    gboolean can = FALSE;
    g_variant_get(res, "(b)", &can);
    g_variant_unref(res);
    return can;
}

GList *
fd_session_get_inhibitors(FdSession *session)
{
    g_return_val_if_fail(FD_IS_SESSION(session), NULL);
    if (!session->proxy)
        return NULL;
    GError *error = NULL;
    GVariant *res = g_dbus_proxy_call_sync(session->proxy, "GetInhibitors", NULL,
                                            G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Called dbus method 'GetInhibitors' failed: %s",
              error ? error->message : "unknown");
        g_clear_error(&error);
        return NULL;
    }
    gchar **paths = NULL;
    g_variant_get(res, "(^ao)", &paths);
    GList *list = NULL;
    if (paths) {
        for (gsize i = 0; paths[i] != NULL; i++) {
            FdSessionInhibitor *inh = fd_session_inhibitor_new(paths[i]);
            if (inh)
                list = g_list_append(list, inh);
        }
        g_strfreev(paths);
    }
    g_variant_unref(res);
    return list;
}

guint
fd_session_get_inhibited_actions(FdSession *session)
{
    g_return_val_if_fail(FD_IS_SESSION(session), 0);
    return session->inhibited_actions;
}
