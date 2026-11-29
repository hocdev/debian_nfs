/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <gio/gdesktopappinfo.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <string.h>

#define APT_BUS "org.debian.apt"
#define APT_PATH "/org/debian/apt"
#define TRANSACTION_IFACE "org.debian.apt.transaction"

typedef struct {
        GtkWidget *dialog;
        GtkProgressBar *progress;
        GtkLabel *status;
        const char *package;
        gboolean finished;
} Removal;

static gboolean
blacklisted (const char *path, const char *name)
{
        g_autofree char *contents = NULL;
        if (!g_file_get_contents (path, &contents, NULL, NULL))
                return FALSE;
        g_auto(GStrv) lines = g_strsplit (contents, "\n", -1);
        for (char **line = lines; *line != NULL; ++line) {
                g_strstrip (*line);
                if (g_str_equal (*line, name))
                        return TRUE;
        }
        return FALSE;
}

static char *
package_owner (const char *filename)
{
        char *argv[] = { "/usr/bin/dpkg", "-S", "--", (char *) filename, NULL };
        g_autofree char *output = NULL;
        int status;
        if (!g_spawn_sync (NULL, argv, NULL, G_SPAWN_STDERR_TO_DEV_NULL,
                           NULL, NULL, &output, NULL, &status, NULL) ||
            !g_spawn_check_wait_status (status, NULL))
                return NULL;
        const char *separator = strstr (output, ": ");
        if (separator == NULL)
                return NULL;
        g_autofree char *name = g_strndup (output, separator - output);
        /* dpkg can report several owners. Use the first package in its list. */
        char *comma = strchr (name, ',');
        if (comma != NULL)
                *comma = '\0';
        return g_strdup (g_strstrip (name));
}

static void
finish_removal (Removal *removal, gboolean succeeded, const char *message)
{
        if (removal->finished)
                return;
        removal->finished = TRUE;
        if (succeeded)
                gtk_progress_bar_set_fraction (removal->progress, 1.0);
        g_autofree char *status = message != NULL ? g_strdup (message) :
                g_strdup_printf (succeeded ? "Uninstalled %s finished" : "Uninstalled %s failed",
                                 removal->package);
        gtk_label_set_text (removal->status, status);
        gtk_dialog_set_response_sensitive (GTK_DIALOG (removal->dialog), GTK_RESPONSE_CLOSE, TRUE);
}

static void
transaction_signal (GDBusProxy *proxy, char *sender, char *signal, GVariant *parameters, gpointer data)
{
        (void) proxy;
        (void) sender;
        Removal *removal = data;
        if (g_str_equal (signal, "Finished") && g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(s)"))) {
                const char *state;
                g_variant_get (parameters, "(&s)", &state);
                finish_removal (removal, g_str_equal (state, "exit-success"), NULL);
        } else if (g_str_equal (signal, "PropertyChanged") &&
                   g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(sv)"))) {
                const char *name;
                g_autoptr(GVariant) value = NULL;
                g_variant_get (parameters, "(&sv)", &name, &value);
                if (g_str_equal (name, "Progress") && g_variant_is_of_type (value, G_VARIANT_TYPE_INT32)) {
                        double percentage = g_variant_get_int32 (value);
                        gtk_progress_bar_set_fraction (removal->progress, CLAMP (percentage, 0, 100) / 100);
                } else if (g_variant_is_of_type (value, G_VARIANT_TYPE_STRING)) {
                        const char *text = g_variant_get_string (value, NULL);
                        if (g_str_equal (name, "ExitState") &&
                            (g_str_equal (text, "exit-success") || g_str_equal (text, "exit-failed")))
                                finish_removal (removal, g_str_equal (text, "exit-success"), NULL);
                        else if (g_str_equal (name, "StatusDetails") && *text != '\0' && !removal->finished)
                                gtk_label_set_text (removal->status, text);
                }
        }
}

static void
run_removal (const char *package, const char *display_name)
{
        g_autofree char *title = g_strdup_printf ("Uninstalling %s", display_name);
        GtkWidget *dialog = gtk_dialog_new_with_buttons (title, NULL, GTK_DIALOG_MODAL,
                                                          "_Close", GTK_RESPONSE_CLOSE, NULL);
        gtk_window_set_default_size (GTK_WINDOW (dialog), 360, -1);
        GtkWidget *content = gtk_dialog_get_content_area (GTK_DIALOG (dialog));
        GtkWidget *label = gtk_label_new (title);
        GtkWidget *progress = gtk_progress_bar_new ();
        gtk_widget_set_margin_start (content, 16);
        gtk_widget_set_margin_end (content, 16);
        gtk_widget_set_margin_top (content, 16);
        gtk_widget_set_margin_bottom (content, 16);
        gtk_box_pack_start (GTK_BOX (content), label, FALSE, FALSE, 8);
        gtk_box_pack_start (GTK_BOX (content), progress, FALSE, FALSE, 8);
        gtk_widget_show_all (dialog);
        gtk_dialog_set_response_sensitive (GTK_DIALOG (dialog), GTK_RESPONSE_CLOSE, FALSE);
        Removal removal = { dialog, GTK_PROGRESS_BAR (progress), GTK_LABEL (label), package, FALSE };

        g_autoptr(GError) error = NULL;
        g_autoptr(GDBusConnection) bus = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, &error);
        g_autoptr(GDBusProxy) transaction = NULL;
        if (bus != NULL) {
                const char *packages[] = { package, NULL };
                g_autoptr(GVariant) reply = g_dbus_connection_call_sync (bus, APT_BUS, APT_PATH, APT_BUS,
                        "RemovePackages", g_variant_new ("(^as)", packages), NULL,
                        G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
                if (reply != NULL &&
                    (g_variant_is_of_type (reply, G_VARIANT_TYPE ("(s)")) ||
                     g_variant_is_of_type (reply, G_VARIANT_TYPE ("(o)")))) {
                        g_autoptr(GVariant) value = g_variant_get_child_value (reply, 0);
                        const char *path = g_variant_get_string (value, NULL);
                        if (g_variant_is_object_path (path))
                                transaction = g_dbus_proxy_new_sync (bus, G_DBUS_PROXY_FLAGS_NONE, NULL,
                                        APT_BUS, path, TRANSACTION_IFACE, NULL, &error);
                }
        }
        if (transaction != NULL) {
                g_signal_connect (transaction, "g-signal", G_CALLBACK (transaction_signal), &removal);
                g_autoptr(GVariant) reply = g_dbus_proxy_call_sync (transaction, "Run", NULL,
                        G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
                if (reply == NULL)
                        finish_removal (&removal, FALSE, error->message);
        } else {
                finish_removal (&removal, FALSE, error != NULL ? error->message : NULL);
        }
        gtk_dialog_run (GTK_DIALOG (dialog));
        if (transaction != NULL)
                g_signal_handlers_disconnect_by_data (transaction, &removal);
        gtk_widget_destroy (dialog);
}

static gboolean
confirm (const char *display_name)
{
        GtkWidget *dialog = gtk_message_dialog_new (NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                GTK_BUTTONS_NONE, "%s", "Are you sure uninstall this application?");
        gtk_message_dialog_format_secondary_text (GTK_MESSAGE_DIALOG (dialog), "%s", display_name);
        gtk_dialog_add_button (GTK_DIALOG (dialog), "_Cancel", GTK_RESPONSE_CANCEL);
        gtk_dialog_add_button (GTK_DIALOG (dialog), "_Uninstall", GTK_RESPONSE_ACCEPT);
        gtk_dialog_set_default_response (GTK_DIALOG (dialog), GTK_RESPONSE_CANCEL);
        int response = gtk_dialog_run (GTK_DIALOG (dialog));
        gtk_widget_destroy (dialog);
        return response == GTK_RESPONSE_ACCEPT;
}

int
main (int argc, char **argv)
{
        if (argc < 2) {
                g_warning ("argc must > 1");
                return 0;
        }

        g_autofree char *desktop_id = g_path_get_basename (argv[1]);
        g_autoptr(GDesktopAppInfo) app = g_desktop_app_info_new (desktop_id);
        if (app == NULL) {
                g_warning ("The desktop file '%s' does not exist", desktop_id);
                return 0;
        }
        const char *filename = g_desktop_app_info_get_filename (app);
        if (filename == NULL)
                return 0;
        if (blacklisted ("/etc/pkg/removeblacklist-desktop", desktop_id)) {
                g_warning ("%s is forbidden uninstall.", desktop_id);
                return 0;
        }
        g_autofree char *package = package_owner (filename);
        if (package != NULL && blacklisted ("/etc/pkg/removeblacklist", package)) {
                g_warning ("%s is forbidden uninstall.", package);
                return 0;
        }
        if (!gtk_init_check (&argc, &argv))
                return 1;

        const char *display_name = g_app_info_get_display_name (G_APP_INFO (app));
        if (!confirm (display_name))
                return 0;
        if (package != NULL) {
                run_removal (package, display_name);
                return 0;
        }

        g_autofree char *user_path = g_build_filename (g_get_user_data_dir (), "applications", NULL);
        g_autofree char *directory = g_path_get_dirname (filename);
        if (g_str_equal (directory, user_path)) {
                if (g_unlink (filename) != 0)
                        g_warning ("Unable to remove %s", filename);
        } else if (g_str_equal (directory, "/usr/share/applications")) {
                char *command[] = { "/usr/bin/pkexec", "/usr/bin/apt-tools-clear", desktop_id, NULL };
                g_spawn_sync (NULL, command, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL, NULL, NULL);
        }
        return 0;
}
