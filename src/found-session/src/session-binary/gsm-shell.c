/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2010 Red Hat, Inc
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://www.gnu.org/licenses/>.
 */

#include <gio/gio.h>

#include "gsm-shell.h"

#define DESKTOP_NAME "org.freedesktop.Desktop"
#define DESKTOP_PATH "/org/freedesktop/Desktop"
#define POWER_DIALOG "org.freedesktop.Desktop.PowerDialog"

struct _GsmShellPrivate {
        GDBusProxy *proxy;
        guint watch_id;
};

enum {
        RESPONSE,
        CANCEL,
        LAST_SIGNAL
};

static guint signals[LAST_SIGNAL];

G_DEFINE_TYPE_WITH_PRIVATE (GsmShell, gsm_shell, G_TYPE_OBJECT)

static const char *const action_names[] = {
        [GSM_SHELL_END_SESSION_DIALOG_TYPE_LOGOUT] = "Logout",
        [GSM_SHELL_END_SESSION_DIALOG_TYPE_SHUTDOWN] = "PowerOff",
        [GSM_SHELL_END_SESSION_DIALOG_TYPE_RESTART] = "Reboot",
};

static void
on_power_signal (GDBusProxy *proxy,
                 const char *sender,
                 const char *name,
                 GVariant   *parameters,
                 GsmShell   *shell)
{
        const char *action;
        gboolean enforce;

        if (g_str_equal (name, "Response") &&
            g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(sb)"))) {
                g_variant_get (parameters, "(&sb)", &action, &enforce);
                for (guint i = 0; i < G_N_ELEMENTS (action_names); i++)
                        if (g_str_equal (action, action_names[i])) {
                                g_signal_emit (shell, signals[RESPONSE], 0, i, enforce);
                                return;
                        }
        } else if (g_str_equal (name, "Cancel") &&
                   g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(s)"))) {
                g_variant_get (parameters, "(&s)", &action);
                for (guint i = 0; i < G_N_ELEMENTS (action_names); i++)
                        if (g_str_equal (action, action_names[i])) {
                                g_signal_emit (shell, signals[CANCEL], 0, i);
                                return;
                        }
        }
}

static void
on_desktop_appeared (GDBusConnection *connection,
                     const char      *name,
                     const char      *owner,
                     gpointer         user_data)
{
        GsmShell *shell = user_data;
        g_autoptr(GError) error = NULL;

        g_clear_object (&shell->priv->proxy);
        shell->priv->proxy = g_dbus_proxy_new_sync (connection, G_DBUS_PROXY_FLAGS_NONE,
                                                   NULL, name, DESKTOP_PATH, POWER_DIALOG,
                                                   NULL, &error);
        if (shell->priv->proxy == NULL) {
                g_warning ("Could not connect to the desktop: %s", error->message);
                return;
        }

        g_signal_connect (shell->priv->proxy, "g-signal", G_CALLBACK (on_power_signal), shell);
}

static void
on_desktop_vanished (GDBusConnection *connection,
                     const char      *name,
                     gpointer         user_data)
{
        GsmShell *shell = user_data;
        g_clear_object (&shell->priv->proxy);
}

static void
gsm_shell_init (GsmShell *shell)
{
        shell->priv = gsm_shell_get_instance_private (shell);
        shell->priv->watch_id = g_bus_watch_name (G_BUS_TYPE_SESSION, DESKTOP_NAME,
                                                 G_BUS_NAME_WATCHER_FLAGS_NONE,
                                                 on_desktop_appeared, on_desktop_vanished,
                                                 shell, NULL);
}

static void
gsm_shell_finalize (GObject *object)
{
        GsmShell *shell = GSM_SHELL (object);
        g_bus_unwatch_name (shell->priv->watch_id);
        g_clear_object (&shell->priv->proxy);
        G_OBJECT_CLASS (gsm_shell_parent_class)->finalize (object);
}

static void
gsm_shell_class_init (GsmShellClass *klass)
{
        G_OBJECT_CLASS (klass)->finalize = gsm_shell_finalize;

        signals[RESPONSE] = g_signal_new ("responsed", G_TYPE_FROM_CLASS (klass),
                                          G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                          G_TYPE_NONE, 2, G_TYPE_INT, G_TYPE_BOOLEAN);
        signals[CANCEL] = g_signal_new ("canceled", G_TYPE_FROM_CLASS (klass),
                                        G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                        G_TYPE_NONE, 1, G_TYPE_INT);
}

GsmShell *
gsm_get_shell (void)
{
        static GsmShell *shell;

        if (shell == NULL) {
                shell = g_object_new (GSM_TYPE_SHELL, NULL);
                g_object_add_weak_pointer (G_OBJECT (shell), (gpointer *) &shell);
        } else {
                g_object_ref (shell);
        }
        return shell;
}

static void
on_inhibitor_dialog_opened (GObject *object, GAsyncResult *result, gpointer data)
{
        g_autoptr(GError) error = NULL;
        g_autoptr(GVariant) reply = g_dbus_proxy_call_finish (G_DBUS_PROXY (object),
                                                            result, &error);
        if (reply == NULL)
                g_warning ("Unable to open shell end session dialog: %s", error->message);
}

gboolean
gsm_shell_show_inhibitor_dialog (GsmShell *shell,
                                 GsmShellEndSessionDialogType type)
{
        if (shell->priv->proxy == NULL || (guint) type >= G_N_ELEMENTS (action_names))
                return FALSE;

        g_dbus_proxy_call (shell->priv->proxy, "ShowInhibitorDialog",
                           g_variant_new ("(s)", action_names[type]),
                           G_DBUS_CALL_FLAGS_NONE, -1, NULL,
                           on_inhibitor_dialog_opened, NULL);
        return TRUE;
}

void
gsm_shell_close_end_session_dialog (GsmShell *shell)
{
        if (shell->priv->proxy != NULL)
                g_dbus_proxy_call (shell->priv->proxy, "Cancel", NULL,
                                   G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}
