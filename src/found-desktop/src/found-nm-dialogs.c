/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <NetworkManager.h>
#include <gtk/gtk.h>
#include <nma-wifi-dialog.h>

static void
connection_activated (GObject *object, GAsyncResult *result, gpointer user_data)
{
        g_autoptr(GError) error = NULL;
        g_autoptr(NMActiveConnection) active = nm_client_activate_connection_finish (
                NM_CLIENT (object), result, &error);
        if (active == NULL)
                g_warning ("Failed to activate connection: (%d) %s", error->code, error->message);
        g_main_loop_quit (user_data);
}

static void
connection_added (GObject *object, GAsyncResult *result, gpointer user_data)
{
        g_autoptr(GError) error = NULL;
        g_autoptr(NMActiveConnection) active = nm_client_add_and_activate_connection_finish (
                NM_CLIENT (object), result, &error);
        if (active == NULL)
                g_warning ("Failed to add new connection: (%d) %s", error->code, error->message);
        g_main_loop_quit (user_data);
}

static NMDevice *
get_wifi_device (NMClient *client, const char *name)
{
        const GPtrArray *devices = nm_client_get_devices (client);
        for (guint i = 0; i < devices->len; i++) {
                NMDevice *device = g_ptr_array_index (devices, i);
                if (!g_strcmp0 (name, nm_object_get_path (NM_OBJECT (device))) ||
                    !g_strcmp0 (name, nm_device_get_iface (device)) ||
                    !g_strcmp0 (name, nm_device_get_udi (device)))
                        return device;
        }
        return NULL;
}

static GtkWidget *
create_enterprise_dialog (NMClient *client, const char *device_name, const char *ap_path)
{
        if (device_name == NULL || ap_path == NULL) {
                g_warning ("Connect 8021x failed: device or access_point missing");
                return NULL;
        }
        NMDevice *device = get_wifi_device (client, device_name);
        if (device == NULL) {
                g_warning ("Connect 8021x failed: didn't find the device.");
                return NULL;
        }
        if (!NM_IS_DEVICE_WIFI (device)) {
                g_warning ("The device %s is not a wifi device.", device_name);
                return NULL;
        }

        NMAccessPoint *ap = nm_device_wifi_get_access_point_by_path (NM_DEVICE_WIFI (device), ap_path);
        if (ap == NULL) {
                g_warning ("didn't find access point with path %s", ap_path);
                return NULL;
        }
        NM80211ApSecurityFlags security = nm_access_point_get_wpa_flags (ap) |
                                         nm_access_point_get_rsn_flags (ap);
        if (!(security & NM_802_11_AP_SEC_KEY_MGMT_802_1X)) {
                g_warning ("Network panel loaded with connect-8021x-wifi but the access point does not support 802.1x");
                return NULL;
        }

        GBytes *ssid = nm_access_point_get_ssid (ap);
        if (ssid == NULL)
                return NULL;
        gsize length;
        const guint8 *bytes = g_bytes_get_data (ssid, &length);
        g_autofree char *name = nm_utils_ssid_to_utf8 (bytes, length);
        g_autofree char *uuid = nm_utils_uuid_generate ();
        g_autoptr(NMConnection) connection = nm_simple_connection_new ();

        NMSetting *identity = nm_setting_connection_new ();
        g_object_set (identity, NM_SETTING_CONNECTION_ID, name, NM_SETTING_CONNECTION_UUID, uuid,
                      NM_SETTING_CONNECTION_TYPE, NM_SETTING_WIRELESS_SETTING_NAME, NULL);
        nm_connection_add_setting (connection, identity);

        NMSetting *wireless = nm_setting_wireless_new ();
        g_object_set (wireless, NM_SETTING_WIRELESS_SSID, ssid, NULL);
        nm_connection_add_setting (connection, wireless);

        NMSetting *wireless_security = nm_setting_wireless_security_new ();
        g_object_set (wireless_security, NM_SETTING_WIRELESS_SECURITY_KEY_MGMT, "wpa-eap", NULL);
        nm_connection_add_setting (connection, wireless_security);

        NMSetting *auth = nm_setting_802_1x_new ();
        nm_setting_802_1x_add_eap_method (NM_SETTING_802_1X (auth), "peap");
        g_object_set (auth, NM_SETTING_802_1X_PHASE2_AUTH, "mschapv2", NULL);
        nm_connection_add_setting (connection, auth);
        return nma_wifi_dialog_new (client, connection, device, ap, FALSE);
}

static void
run_dialog (NMClient *client, GtkWidget *dialog)
{
        if (dialog == NULL)
                return;

        gtk_window_present (GTK_WINDOW (dialog));
        if (gtk_dialog_run (GTK_DIALOG (dialog)) != GTK_RESPONSE_OK) {
                gtk_widget_destroy (dialog);
                return;
        }

        NMDevice *device = NULL;
        NMAccessPoint *ap = NULL;
        g_autoptr(NMConnection) connection = nma_wifi_dialog_get_connection (
                NMA_WIFI_DIALOG (dialog), &device, &ap);
        if (connection == NULL) {
                gtk_widget_destroy (dialog);
                return;
        }
        gtk_widget_hide (dialog);
        const char *path = ap != NULL ? nm_object_get_path (NM_OBJECT (ap)) : NULL;
        const GPtrArray *connections = nm_client_get_connections (client);
        NMConnection *match = NULL;
        for (guint i = 0; i < connections->len; i++) {
                NMConnection *existing = g_ptr_array_index (connections, i);
                if (nm_connection_compare (existing, connection, NM_SETTING_COMPARE_FLAG_FUZZY)) {
                        match = existing;
                        break;
                }
        }

        g_autoptr(GMainLoop) loop = g_main_loop_new (NULL, FALSE);
        if (match != NULL)
                nm_client_activate_connection_async (client, match, device, path, NULL, connection_activated, loop);
        else
                nm_client_add_and_activate_connection_async (client, connection, device, path, NULL, connection_added, loop);
        g_main_loop_run (loop);
        gtk_widget_destroy (dialog);
}

int
main (int argc, char **argv)
{
        gboolean hidden = FALSE, enterprise = FALSE, create = FALSE, help = FALSE;
        g_autofree char *device = NULL;
        g_autofree char *access_point = NULL;
        const GOptionEntry options[] = {
                { "connect-hidden", 'H', 0, G_OPTION_ARG_NONE, &hidden, "Run a dialog to connect to hidden network.", NULL },
                { "connect-8021x", 'X', 0, G_OPTION_ARG_NONE, &enterprise,
                  "Run a dialog to connect to 8021x network, '--device' and '--access-point' is necessary.", NULL },
                { "create-wifi", 'W', 0, G_OPTION_ARG_NONE, &create, "Run a dialog to create wifi network", NULL },
                { "device", 'd', 0, G_OPTION_ARG_STRING, &device, "The device you want to connect.", NULL },
                { "access-point", 'a', 0, G_OPTION_ARG_STRING, &access_point, "The access point path you want to connect.", NULL },
                { "help", 'h', 0, G_OPTION_ARG_NONE, &help, "Show help options", NULL },
                { NULL }
        };
        g_autoptr(GOptionContext) context = g_option_context_new (NULL);
        g_option_context_set_summary (context, "Create or connect new network dialogs.");
        g_option_context_add_main_entries (context, options, NULL);
        if (!g_option_context_parse (context, &argc, &argv, NULL) || help || (!hidden && !enterprise && !create)) {
                g_autofree char *usage = g_option_context_get_help (context, TRUE, NULL);
                g_print ("%s", usage);
                return 0;
        }

        if (!gtk_init_check (&argc, &argv))
                return 1;
        g_autoptr(GApplication) app = g_application_new ("org.found.desktop.NetworkDialogs", G_APPLICATION_DEFAULT_FLAGS);
        g_autoptr(GError) error = NULL;
        if (!g_application_register (app, NULL, &error)) {
                g_warning ("nm dialog registered failed: %s", error->message);
                return 0;
        }
        if (g_application_get_is_remote (app)) {
                g_message ("An instance of NetworkDialog is already running, exiting");
                return 0;
        }
        g_autoptr(NMClient) client = nm_client_new (NULL, &error);
        if (client == NULL) {
                g_warning ("Create nm client failed: %s", error->message);
                return 0;
        }

        GtkWidget *dialog = NULL;
        if (hidden) {
                dialog = nma_wifi_dialog_new_for_hidden (client);
        } else if (enterprise) {
                dialog = create_enterprise_dialog (client, device, access_point);
        } else {
                NMClientPermissionResult permission = nm_client_get_permission_result (
                        client, NM_CLIENT_PERMISSION_WIFI_SHARE_OPEN);
                if (permission != NM_CLIENT_PERMISSION_RESULT_YES && permission != NM_CLIENT_PERMISSION_RESULT_AUTH)
                        g_warning ("Can't create wifi network now, maybe you don't have permission");
                else
                        dialog = nma_wifi_dialog_new_for_create (client);
        }
        run_dialog (client, dialog);
        return 0;
}
