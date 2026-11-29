#include <glib-object.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <stdlib.h>
#include <string.h>
#include "found-desktop-utils.h"

#define FD_TYPE_PANEL_LAUNCHERS (fd_panel_launchers_get_type())
#define FD_PANEL_LAUNCHERS(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), FD_TYPE_PANEL_LAUNCHERS, FdPanelLaunchers))
#define FD_IS_PANEL_LAUNCHERS(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), FD_TYPE_PANEL_LAUNCHERS))

typedef struct _FdPanelLaunchers {
    GObject parent_instance;
    GSettings *settings;
} FdPanelLaunchers;

typedef struct _FdPanelLaunchersClass {
    GObjectClass parent_class;
} FdPanelLaunchersClass;

enum {
    SIGNAL_CHANGED,
    LAST_SIGNAL
};

static guint launcher_signals[LAST_SIGNAL] = { 0 };

GType fd_panel_launchers_get_type(void);
G_DEFINE_TYPE(FdPanelLaunchers, fd_panel_launchers, G_TYPE_OBJECT)

static void
on_launchers_changed(GSettings *settings G_GNUC_UNUSED,
                     const gchar *key G_GNUC_UNUSED,
                     gpointer user_data)
{
    g_signal_emit(FD_PANEL_LAUNCHERS(user_data), launcher_signals[SIGNAL_CHANGED], 0);
}

static void
fd_panel_launchers_dispose(GObject *object)
{
    FdPanelLaunchers *self = FD_PANEL_LAUNCHERS(object);
    g_clear_object(&self->settings);
    G_OBJECT_CLASS(fd_panel_launchers_parent_class)->dispose(object);
}

static void
fd_panel_launchers_init(FdPanelLaunchers *self)
{
    self->settings = g_settings_new("org.cdos");
    if (self->settings) {
        g_signal_connect(self->settings, "changed::panel-launchers",
                         G_CALLBACK(on_launchers_changed), self);
    }
}

static void
fd_panel_launchers_class_init(FdPanelLaunchersClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = fd_panel_launchers_dispose;

    launcher_signals[SIGNAL_CHANGED] = g_signal_new(
        "changed",
        G_TYPE_FROM_CLASS(klass),
        G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL,
        G_TYPE_NONE, 0);
}

FdPanelLaunchers *
fd_panel_launchers_new(void)
{
    return g_object_new(FD_TYPE_PANEL_LAUNCHERS, NULL);
}

gchar **
fd_panel_launchers_get_apps(FdPanelLaunchers *self)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), NULL);
    return g_settings_get_strv(self->settings, "panel-launchers");
}

gboolean
fd_panel_launchers_set_apps(FdPanelLaunchers *self, const gchar * const *apps)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), FALSE);
    return g_settings_set_strv(self->settings, "panel-launchers", apps);
}

gint
fd_panel_launchers_get_max_count(FdPanelLaunchers *self)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), 0);
    return g_settings_get_int(self->settings, "panel-launchers-max-number");
}

gboolean
fd_panel_launchers_set_max_count(FdPanelLaunchers *self, gint max_count)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), FALSE);
    return g_settings_set_int(self->settings, "panel-launchers-max-number", max_count);
}

gboolean
fd_panel_launchers_has_app(FdPanelLaunchers *self, const gchar *app_id)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), FALSE);
    if (!app_id)
        return FALSE;
    gchar **apps = fd_panel_launchers_get_apps(self);
    gboolean found = FALSE;
    if (apps) {
        for (gsize i = 0; apps[i] != NULL; i++) {
            if (g_strcmp0(apps[i], app_id) == 0) {
                found = TRUE;
                break;
            }
        }
        g_strfreev(apps);
    }
    return found;
}

gboolean
fd_panel_launchers_add_app(FdPanelLaunchers *self, const gchar *app_id, gint pos)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), FALSE);
    if (!app_id)
        return FALSE;
    if (fd_panel_launchers_has_app(self, app_id))
        return TRUE;

    GDesktopAppInfo *info = g_desktop_app_info_new(app_id);
    if (!info) {
        g_log("FoundDesktop", G_LOG_LEVEL_WARNING, "Invalid application id: %s", app_id);
        return FALSE;
    }
    g_object_unref(info);

    gchar **apps = fd_panel_launchers_get_apps(self);
    gchar **updated = fd_strv_insert(apps, app_id, pos);
    gboolean ok = fd_panel_launchers_set_apps(self, (const gchar * const *)updated);
    g_strfreev(apps);
    g_strfreev(updated);
    return ok;
}

gboolean
fd_panel_launchers_remove_app(FdPanelLaunchers *self, const gchar *app_id)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), FALSE);
    if (!app_id)
        return FALSE;
    gchar **apps = fd_panel_launchers_get_apps(self);
    if (!apps)
        return FALSE;
    gchar **updated = fd_strv_del_by_str(apps, app_id);
    gboolean ok = fd_panel_launchers_set_apps(self, (const gchar * const *)updated);
    g_strfreev(updated);
    return ok;
}

GDesktopAppInfo *
fd_panel_launchers_get_app_info(FdPanelLaunchers *self, const gchar *app_id)
{
    g_return_val_if_fail(FD_IS_PANEL_LAUNCHERS(self), NULL);
    if (!app_id)
        return NULL;

    gchar *dir = g_build_filename(g_get_user_data_dir(), "panel-launchers", NULL);
    gchar *path = g_build_filename(dir, app_id, NULL);
    g_free(dir);

    GDesktopAppInfo *info = NULL;
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        info = g_desktop_app_info_new_from_filename(path);
    }
    g_free(path);

    if (!info) {
        info = g_desktop_app_info_new(app_id);
    }
    return info;
}

void
fd_panel_launchers_reset(FdPanelLaunchers *self)
{
    g_return_if_fail(FD_IS_PANEL_LAUNCHERS(self));
    g_settings_reset(self->settings, "panel-launchers");
}
