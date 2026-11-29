/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2006 Vincent Untz
 * Copyright (C) 2008 Red Hat, Inc.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street - Suite 500, Boston, MA
 * 02110-1335, USA.
 *
 * Authors:
 *	Vincent Untz <vuntz@gnome.org>
 */

#include <config.h>

#include <glib/gi18n.h>
#include <gtk/gtk.h>
#include <found/gtk.h>
#ifdef HAVE_OLD_UPOWER
#define UPOWER_ENABLE_DEPRECATED 1
#include <upower.h>
#endif

#include "gsm-logout-dialog.h"
#include "gsm-system.h"
#include "gsm-icon-names.h"

#define GSM_LOGOUT_DIALOG_GET_PRIVATE(o)                                \
        (G_TYPE_INSTANCE_GET_PRIVATE ((o), GSM_TYPE_LOGOUT_DIALOG, GsmLogoutDialogPrivate))

/* Shared with gsm-fail-whale-dialog.c */
#define AUTOMATIC_ACTION_TIMEOUT 60

#define LOCKDOWN_SCHEMA            "org.cdos.desktop.lockdown"
#define KEY_DISABLE_USER_SWITCHING "disable-user-switching"

struct _GsmLogoutDialogPrivate
{
        GsmDialogLogoutType  type;

#ifdef HAVE_OLD_UPOWER
        UpClient            *up_client;
#endif
        GsmSystem           *system;

        int                  timeout;
        unsigned int         timeout_id;

        unsigned int         default_response;
        gchar               *primary_text;

};

static GsmLogoutDialog *current_dialog = NULL;

static void gsm_logout_dialog_set_timeout  (GsmLogoutDialog *logout_dialog);

static void gsm_logout_dialog_destroy  (GsmLogoutDialog *logout_dialog,
                                        gpointer         data);

static void gsm_logout_dialog_show     (GsmLogoutDialog *logout_dialog,
                                        gpointer         data);

enum {
        PROP_0,
        PROP_MESSAGE_TYPE
};

G_DEFINE_TYPE (GsmLogoutDialog, gsm_logout_dialog, GTK_TYPE_MESSAGE_DIALOG);

static void
gsm_logout_dialog_set_property (GObject      *object,
                                guint         prop_id,
                                const GValue *value,
                                GParamSpec   *pspec)
{
        switch (prop_id) {
        case PROP_MESSAGE_TYPE:
                break;
        default:
                G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
                break;
        }
}

static void
gsm_logout_dialog_get_property (GObject     *object,
                                guint        prop_id,
                                GValue      *value,
                                GParamSpec  *pspec)
{
        switch (prop_id) {
        case PROP_MESSAGE_TYPE:
                g_value_set_enum (value, GTK_MESSAGE_WARNING);
                break;
        default:
                G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
                break;
        }
}

static void
gsm_logout_dialog_class_init (GsmLogoutDialogClass *klass)
{
        GObjectClass *gobject_class;

        gobject_class = G_OBJECT_CLASS (klass);

        /* This is a workaround to avoid a stupid crash: libgnomeui
         * listens for the "show" signal on all GtkMessageDialog and
         * gets the "message-type" of the dialogs. We will crash when
         * it accesses this property if we don't override it since we
         * didn't define it. */
        gobject_class->set_property = gsm_logout_dialog_set_property;
        gobject_class->get_property = gsm_logout_dialog_get_property;

        g_object_class_override_property (gobject_class,
                                          PROP_MESSAGE_TYPE,
                                          "message-type");

        g_type_class_add_private (klass, sizeof (GsmLogoutDialogPrivate));
}

static void
gsm_logout_dialog_init (GsmLogoutDialog *logout_dialog)
{
        logout_dialog->priv = GSM_LOGOUT_DIALOG_GET_PRIVATE (logout_dialog);

        logout_dialog->priv->timeout_id = 0;
        logout_dialog->priv->timeout = 0;
        logout_dialog->priv->default_response = GTK_RESPONSE_CANCEL;

        gtk_window_set_skip_taskbar_hint (GTK_WINDOW (logout_dialog), TRUE);
        gtk_window_set_keep_above (GTK_WINDOW (logout_dialog), TRUE);
        gtk_window_stick (GTK_WINDOW (logout_dialog));

#ifdef HAVE_OLD_UPOWER
        logout_dialog->priv->up_client = up_client_new ();
#endif

        logout_dialog->priv->system = gsm_get_system ();

        g_signal_connect (logout_dialog,
                          "destroy",
                          G_CALLBACK (gsm_logout_dialog_destroy),
                          NULL);

        g_signal_connect (logout_dialog,
                          "show",
                          G_CALLBACK (gsm_logout_dialog_show),
                          NULL);
}

static void
gsm_logout_dialog_destroy (GsmLogoutDialog *logout_dialog,
                           gpointer         data)
{
        if (logout_dialog->priv->timeout_id != 0) {
                g_source_remove (logout_dialog->priv->timeout_id);
                logout_dialog->priv->timeout_id = 0;
        }

#ifdef HAVE_OLD_UPOWER 
        if (logout_dialog->priv->up_client) {
                g_object_unref (logout_dialog->priv->up_client);
                logout_dialog->priv->up_client = NULL;
        }
#endif

        g_clear_object (&logout_dialog->priv->system);

        current_dialog = NULL;
}

/*static gboolean
gsm_logout_supports_system_suspend (gsmlogoutdialog *logout_dialog)
{
#if defined(have_systemd)
        return gsm_system_can_suspend (logout_dialog->priv->system);
#elif defined(have_old_upower)
        return up_client_get_can_suspend (logout_dialog->priv->up_client);
#endif
}

static gboolean
gsm_logout_supports_system_hibernate (GsmLogoutDialog *logout_dialog)
{
#if defined(HAVE_SYSTEMD)
        return gsm_system_can_hibernate (logout_dialog->priv->system);
#elif defined(HAVE_OLD_UPOWER)
        return up_client_get_can_hibernate (logout_dialog->priv->up_client);
#endif
}*/

static gboolean
gsm_logout_supports_switch_user (GsmLogoutDialog *logout_dialog)
{
        GSettings *settings;
        gboolean   ret;

        settings = g_settings_new (LOCKDOWN_SCHEMA);
        ret = !g_settings_get_boolean (settings, KEY_DISABLE_USER_SWITCHING);
        g_object_unref (settings);

        return ret;
}

static void
gsm_logout_dialog_show (GsmLogoutDialog *logout_dialog, gpointer user_data)
{
        gsm_logout_dialog_set_timeout (logout_dialog);
}

static gboolean
gsm_logout_dialog_timeout (gpointer data)
{
        GsmLogoutDialog *logout_dialog;
        char            *seconds_warning;
        char            *secondary_text;
        int              seconds_to_show;
        char            *show_message;

        logout_dialog = (GsmLogoutDialog *) data;

        if (!logout_dialog->priv->timeout) {
                gtk_dialog_response (GTK_DIALOG (logout_dialog),
                                     logout_dialog->priv->default_response);

                return FALSE;
        }

        if (logout_dialog->priv->timeout <= 60) {
                seconds_to_show = logout_dialog->priv->timeout;
        } else {
                seconds_to_show = (logout_dialog->priv->timeout/10) * 10;

                if (logout_dialog->priv->timeout % 10)
                        seconds_to_show += 10;
        }

        switch (logout_dialog->priv->type) {
        case GSM_DIALOG_LOGOUT_TYPE_LOGOUT:
                /* This string is shared with gsm-fail-whale-dialog.c */
                seconds_warning = ngettext ("You will be automatically logged "
                                            "out in %d second.",
                                            "You will be automatically logged "
                                            "out in %d seconds.",
                                            seconds_to_show);
                break;

        case GSM_DIALOG_LOGOUT_TYPE_SHUTDOWN:
                seconds_warning = ngettext ("This system will be automatically "
                                            "shut down in %d second.",
                                            "This system will be automatically "
                                            "shut down in %d seconds.",
                                            seconds_to_show);
                break;

        case GSM_DIALOG_LOGOUT_TYPE_REBOOT:
                seconds_warning = ngettext ("This system will be automatically "
                                            "restarted in %d second.",
                                            "This system will be automatically "
                                            "restarted in %d seconds.",
                                            seconds_to_show);
                break;

        default:
                g_assert_not_reached ();
        }

        if (!gsm_system_is_login_session (logout_dialog->priv->system)) {

                secondary_text = g_strconcat (seconds_warning, NULL);

                if (logout_dialog->priv->type == GSM_DIALOG_LOGOUT_TYPE_LOGOUT)
                {
                        char *name, *tmp;

                        name = g_locale_to_utf8 (g_get_user_name (), -1, NULL, NULL, NULL);
                        /*
                        if (!name || name[0] == '\0' || strcmp (name, "Unknown") == 0) {
                                name = g_locale_to_utf8 (g_get_user_name (), -1 , NULL, NULL, NULL);

                        }

                        if (!name) {
                                name = g_strdup (g_get_user_name ());
                        }
                        */
                        tmp = g_strdup_printf (_("You are currently logged in as \"%s\"."), name);
                        secondary_text = g_strconcat (tmp, "，", secondary_text, NULL);
                        g_free (tmp);
                        g_free (name);
                }
                if (logout_dialog->priv->type != GSM_DIALOG_LOGOUT_TYPE_LOGOUT)
                {
                    GsmSystem *system = logout_dialog->priv->system;
                    gint n_users = 1;
                    n_users = gsm_system_get_n_users (system);
                    char *tmp = NULL;
                    if (n_users >= 2)
                    {
                        char *tmp = g_strdup_printf (_("%d users are currently logged in."), n_users);
                        secondary_text = g_strconcat (tmp, "\n", secondary_text, NULL);
                        g_free (tmp);
                    }
                }

	} else {
		secondary_text = g_strdup (seconds_warning);
	}
        /*
        gtk_message_dialog_format_secondary_text (GTK_MESSAGE_DIALOG (logout_dialog),
                                                  secondary_text,
                                                  seconds_to_show,
                                                  NULL); */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
        show_message = g_strdup_printf (secondary_text, seconds_to_show);
#pragma GCC diagnostic pop
        g_object_set (logout_dialog,
		      "text", show_message,
		      NULL);
        logout_dialog->priv->timeout--;
        g_free (show_message);

        g_free (secondary_text);

        return TRUE;
}

static void
gsm_logout_dialog_set_timeout (GsmLogoutDialog *logout_dialog)
{
        logout_dialog->priv->timeout = AUTOMATIC_ACTION_TIMEOUT;

        /* Sets the secondary text */
        gsm_logout_dialog_timeout (logout_dialog);

        if (logout_dialog->priv->timeout_id != 0) {
                g_source_remove (logout_dialog->priv->timeout_id);
                logout_dialog->priv->timeout_id = 0;
        }

        logout_dialog->priv->timeout_id = g_timeout_add (1000,
                                                         gsm_logout_dialog_timeout,
                                                         logout_dialog);
}

static GtkWidget *
gsm_get_dialog (GsmDialogLogoutType type,
                GdkScreen          *screen,
                guint32             activate_time)
{
        GsmLogoutDialog *logout_dialog;
        GtkWidget       *dialog_image;
        const char      *primary_text;
        const char      *icon_name;
        GtkWidget       *message_area, *content_area;
        if (current_dialog != NULL) {
                gtk_widget_destroy (GTK_WIDGET (current_dialog));
        }

        logout_dialog = g_object_new (GSM_TYPE_LOGOUT_DIALOG, NULL);

        current_dialog = logout_dialog;
	gtk_window_set_default_size (GTK_WINDOW (logout_dialog), 430, -1);

        gtk_window_set_title (GTK_WINDOW (logout_dialog), "");

        content_area = gtk_dialog_get_content_area (GTK_DIALOG (logout_dialog));

        message_area =  gtk_message_dialog_get_message_area (GTK_MESSAGE_DIALOG (logout_dialog));
        gtk_widget_set_margin_top(GTK_WIDGET (message_area), 10);

        logout_dialog->priv->type = type;

        icon_name = NULL;
        primary_text = NULL;

        switch (type) {
        case GSM_DIALOG_LOGOUT_TYPE_LOGOUT:
                icon_name    = GSM_ICON_LOGOUT;
                //primary_text = _("Log out of this system now?");
                logout_dialog->priv->default_response = GSM_LOGOUT_RESPONSE_LOGOUT;

//		g_print ("%s %d\n", __func__, __LINE__);
/*                if (gsm_logout_supports_switch_user (logout_dialog)) {
                        gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                               _("_Switch User"),
                                               GSM_LOGOUT_RESPONSE_SWITCH_USER);
                }*/
                 
//		g_print ("%s %d\n", __func__, __LINE__);
                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                       _("_Cancel"),
                                       GTK_RESPONSE_CANCEL);
                /*
                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                               _("_Switch User"),
                                               GSM_LOGOUT_RESPONSE_SWITCH_USER);

                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                               _("L_ock Screen"),
                                               GSM_LOGOUT_RESPONSE_LOCK_SCREEN);
                
                //系统监视器
                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                       _("System _Monitor"),
                                       GSM_LOGOUT_RESPONSE_SYSTEM_MONITOR);
                */
                gtk_window_set_title (GTK_WINDOW (logout_dialog), _("Logout"));

                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                       _("_Log Out"),
                                       GSM_LOGOUT_RESPONSE_LOGOUT);
                break;
        case GSM_DIALOG_LOGOUT_TYPE_SHUTDOWN:
                icon_name    = GSM_ICON_SHUTDOWN;
                //primary_text = _("Shut down this system now?");
                logout_dialog->priv->default_response = GSM_LOGOUT_RESPONSE_SHUTDOWN;
                gtk_window_set_title (GTK_WINDOW (logout_dialog), _("Shutdown"));

/*                if (gsm_logout_supports_system_suspend (logout_dialog)) {
                        gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                               _("S_uspend"),
                                               GSM_LOGOUT_RESPONSE_SLEEP);
                }

                if (gsm_logout_supports_system_hibernate (logout_dialog)) {
                        gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                               _("_Hibernate"),
                                               GSM_LOGOUT_RESPONSE_HIBERNATE);
                }

                if (gsm_system_can_restart (logout_dialog->priv->system)) {
                        gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                               _("_Restart"),
                                               GSM_LOGOUT_RESPONSE_REBOOT);
                } */

                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                       _("_Cancel"),
                                       GTK_RESPONSE_CANCEL);

                //if (gsm_system_can_shutdown (logout_dialog->priv->system)) {
                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                       _("_Shut Down"),
                                       GSM_LOGOUT_RESPONSE_SHUTDOWN);
                //}
                break;
        case GSM_DIALOG_LOGOUT_TYPE_REBOOT:
                icon_name    = GSM_ICON_SHUTDOWN;
                //primary_text = _("Restart this system now?");
                gtk_window_set_title (GTK_WINDOW (logout_dialog), _("Reboot"));
                logout_dialog->priv->default_response = GSM_LOGOUT_RESPONSE_REBOOT;

                gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                       _("_Cancel"),
                                       GTK_RESPONSE_CANCEL);

                if (gsm_system_can_restart (logout_dialog->priv->system)) {
                        gtk_dialog_add_button (GTK_DIALOG (logout_dialog),
                                               _("_Restart"),
                                               GSM_LOGOUT_RESPONSE_REBOOT);
                }
                break;
        default:
                g_assert_not_reached ();
        }
        gtk_dialog_set_button_attention_for_response (GTK_DIALOG (logout_dialog),
                                                logout_dialog->priv->default_response,
                                                GTK_ATTENTION_SUGGESTED);
        gtk_message_dialog_set_content_halign (GTK_MESSAGE_DIALOG (logout_dialog), GTK_ALIGN_FILL, 0.5);

	gtk_window_set_icon_name (GTK_WINDOW (logout_dialog), icon_name);
        gtk_window_set_position (GTK_WINDOW (logout_dialog), GTK_WIN_POS_CENTER_ALWAYS);

        gtk_dialog_set_default_response (GTK_DIALOG (logout_dialog),
                                         logout_dialog->priv->default_response);

        gtk_window_set_screen (GTK_WINDOW (logout_dialog), screen);
        return GTK_WIDGET (logout_dialog);
}

GtkWidget *
gsm_get_shutdown_dialog (GdkScreen           *screen,
                         guint32              activate_time,
                         GsmDialogLogoutType  type)
{
        return gsm_get_dialog (type,
                               screen,
                               activate_time);
}

GtkWidget *
gsm_get_logout_dialog (GdkScreen *screen,
                       guint32    activate_time)
{
        return gsm_get_dialog (GSM_DIALOG_LOGOUT_TYPE_LOGOUT,
                               screen,
                               activate_time);
}
