/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <config.h>
#include <glib/gi18n.h>
#include <shell/cc-panel.h>

typedef struct
{
    CcPanel parent_instance;
    GSettings *remote;
    GSettings *vino;
    GCancellable *operation;
    GtkSwitch *enabled;
    GtkSwitch *password_auth;
    GtkEntry *password;
    GtkLabel *status;
    gulong change_service_handler;
    gboolean requested_enabled;
} CcRemotePanel;

typedef CcPanelClass CcRemotePanelClass;

G_DEFINE_TYPE (CcRemotePanel, cc_remote_panel, CC_TYPE_PANEL)

static GSettings *
open_settings (const char *id)
{
    GSettingsSchemaSource *source = g_settings_schema_source_get_default ();
    g_autoptr(GSettingsSchema) schema =
        source ? g_settings_schema_source_lookup (source, id, TRUE) : NULL;

    return schema ? g_settings_new_full (schema, NULL, NULL) : NULL;
}

static GtkSwitch *
add_switch (GtkGrid *grid, int row, const char *title)
{
    GtkWidget *label = gtk_label_new (title);
    GtkWidget *control = gtk_switch_new ();

    gtk_widget_set_hexpand (label, TRUE);
    gtk_widget_set_halign (label, GTK_ALIGN_START);
    gtk_label_set_line_wrap (GTK_LABEL (label), TRUE);
    gtk_widget_set_valign (control, GTK_ALIGN_CENTER);
    gtk_grid_attach (grid, label, 0, row, 1, 1);
    gtk_grid_attach (grid, control, 1, row, 1, 1);
    gtk_label_set_mnemonic_widget (GTK_LABEL (label), control);
    return GTK_SWITCH (control);
}

static void
service_finished (GObject *source, GAsyncResult *result, gpointer data)
{
    g_autoptr(CcPanel) owner = data;
    CcRemotePanel *self = (CcRemotePanel *) owner;
    g_autoptr(GError) error = NULL;
    gboolean ok = g_subprocess_wait_check_finish (G_SUBPROCESS (source), result, &error);

    if (!self->operation || g_cancellable_is_cancelled (self->operation))
        return;

    if (ok)
    {
        if (!g_settings_set_boolean (self->remote, "enabled", self->requested_enabled))
            gtk_label_set_text (self->status, _("Could not save the remote desktop setting."));
    }
    else
        gtk_label_set_text (self->status, _("Could not change the state of the Vino service."));

    gboolean enabled = g_settings_get_boolean (self->remote, "enabled");
    g_signal_handler_block (self->enabled, self->change_service_handler);
    gtk_switch_set_state (self->enabled, enabled);
    gtk_switch_set_active (self->enabled, enabled);
    g_signal_handler_unblock (self->enabled, self->change_service_handler);
    gtk_widget_set_sensitive (GTK_WIDGET (self->enabled),
                              g_settings_is_writable (self->remote, "enabled"));
}

static gboolean
set_service_state (GtkSwitch *control, gboolean enabled, CcRemotePanel *self)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GSubprocess) service = NULL;

    if (!gtk_widget_get_sensitive (GTK_WIDGET (control)))
        return TRUE;

    if (enabled == g_settings_get_boolean (self->remote, "enabled"))
        return FALSE;

    gtk_label_set_text (self->status, "");
    service = g_subprocess_new (G_SUBPROCESS_FLAGS_STDERR_SILENCE, &error, "systemctl",
                                "--user", enabled ? "start" : "stop", "vino-server.service", NULL);
    if (!service)
    {
        gtk_label_set_text (self->status, _("Could not contact the user service manager."));
        g_signal_handler_block (control, self->change_service_handler);
        gtk_switch_set_active (control, !enabled);
        g_signal_handler_unblock (control, self->change_service_handler);
        return TRUE;
    }

    self->requested_enabled = enabled;
    gtk_widget_set_sensitive (GTK_WIDGET (control), FALSE);
    g_subprocess_wait_check_async (service, self->operation, service_finished, g_object_ref (self));
    return TRUE;
}

static gboolean
set_password_auth (GtkSwitch *control, gboolean enabled, CcRemotePanel *self)
{
    const char *methods[] = { enabled ? "vnc" : "none", NULL };

    if (!g_settings_set_strv (self->vino, "authentication-methods", methods))
        return TRUE;

    gtk_widget_set_sensitive (GTK_WIDGET (self->password), enabled);
    return FALSE;
}

static void
save_password (CcRemotePanel *self)
{
    const char *password = gtk_entry_get_text (self->password);
    gsize length = strlen (password);

    if (length == 0 || length > 8)
    {
        gtk_label_set_text (self->status, _("Use a VNC password of 1 to 8 bytes."));
        return;
    }

    g_autofree char *encoded = g_base64_encode ((const guchar *) password, length);
    if (g_settings_set_string (self->vino, "vnc-password", encoded))
    {
        gtk_entry_set_text (self->password, "");
        gtk_label_set_text (self->status, _("Password saved."));
    }
    else
        gtk_label_set_text (self->status, _("Could not save the VNC password."));
}

static void
cancel_operation (CcRemotePanel *self)
{
    if (self->operation)
        g_cancellable_cancel (self->operation);
}

static void
cc_remote_panel_dispose (GObject *object)
{
    CcRemotePanel *self = (CcRemotePanel *) object;

    g_clear_object (&self->remote);
    g_clear_object (&self->vino);
    g_clear_object (&self->operation);
    G_OBJECT_CLASS (cc_remote_panel_parent_class)->dispose (object);
}

static void
cc_remote_panel_class_init (CcRemotePanelClass *klass)
{
    G_OBJECT_CLASS (klass)->dispose = cc_remote_panel_dispose;
}

static void
cc_remote_panel_init (CcRemotePanel *self)
{
    GtkWidget *outer = gtk_box_new (GTK_ORIENTATION_VERTICAL, 16);
    GtkGrid *grid = GTK_GRID (gtk_grid_new ());
    GtkWidget *save = gtk_button_new_with_mnemonic (_("_Save password"));
    GtkSwitch *control;

    self->remote = open_settings ("org.cdos.desktop.system.remote");
    self->vino = open_settings ("org.gnome.Vino");
    self->operation = g_cancellable_new ();
    g_signal_connect_swapped (self, "destroy", G_CALLBACK (cancel_operation), self);

    gtk_container_set_border_width (GTK_CONTAINER (outer), 24);
    gtk_grid_set_row_spacing (grid, 14);
    gtk_grid_set_column_spacing (grid, 16);
    gtk_box_pack_start (GTK_BOX (outer), GTK_WIDGET (grid), FALSE, FALSE, 0);
    gtk_container_add (GTK_CONTAINER (self), outer);
    self->enabled = add_switch (grid, 0, _("Enable remote desktop access"));
    control = add_switch (grid, 1, _("Allow remote users to control the screen"));
    GtkSwitch *prompt = add_switch (grid, 2, _("Ask before allowing a connection"));
    self->password_auth = add_switch (grid, 3, _("Require a VNC password"));
    self->password = GTK_ENTRY (gtk_entry_new ());
    gtk_entry_set_visibility (self->password, FALSE);
    gtk_entry_set_input_purpose (self->password, GTK_INPUT_PURPOSE_PASSWORD);
    gtk_entry_set_placeholder_text (self->password, _("VNC password"));
    gtk_grid_attach (grid, GTK_WIDGET (self->password), 0, 4, 1, 1);
    gtk_grid_attach (grid, save, 1, 4, 1, 1);
    self->status = GTK_LABEL (gtk_label_new (""));
    gtk_label_set_line_wrap (self->status, TRUE);
    gtk_widget_set_halign (GTK_WIDGET (self->status), GTK_ALIGN_START);
    gtk_box_pack_start (GTK_BOX (outer), GTK_WIDGET (self->status), FALSE, FALSE, 0);
    gtk_widget_show_all (outer);

    if (!self->remote || !self->vino)
    {
        gtk_widget_set_sensitive (GTK_WIDGET (grid), FALSE);
        gtk_label_set_text (self->status, _("The Vino remote desktop service is not installed."));
        return;
    }

    gtk_switch_set_active (self->enabled, g_settings_get_boolean (self->remote, "enabled"));
    g_settings_bind_writable (self->remote, "enabled", self->enabled, "sensitive", FALSE);
    g_settings_bind (self->vino, "view-only", control, "active", G_SETTINGS_BIND_INVERT_BOOLEAN);
    g_settings_bind (self->vino, "prompt-enabled", prompt, "active", G_SETTINGS_BIND_DEFAULT);
    g_auto(GStrv) auth = g_settings_get_strv (self->vino, "authentication-methods");
    gboolean password_auth = g_strv_contains ((const char *const *) auth, "vnc");
    gtk_switch_set_active (self->password_auth, password_auth);
    gtk_widget_set_sensitive (GTK_WIDGET (self->password), password_auth);
    g_settings_bind_writable (self->vino, "authentication-methods", self->password_auth,
                              "sensitive", FALSE);
    g_object_bind_property (self->password, "sensitive", save, "sensitive", G_BINDING_SYNC_CREATE);
    self->change_service_handler =
        g_signal_connect (self->enabled, "state-set", G_CALLBACK (set_service_state), self);
    g_signal_connect (self->password_auth, "state-set", G_CALLBACK (set_password_auth), self);
    g_signal_connect_swapped (save, "clicked", G_CALLBACK (save_password), self);
    g_signal_connect_swapped (self->password, "activate", G_CALLBACK (save_password), self);
}
