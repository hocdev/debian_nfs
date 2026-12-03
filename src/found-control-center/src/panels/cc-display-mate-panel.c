/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <config.h>
#include <gdk/gdkx.h>
#include <glib/gi18n.h>
#include <stdio.h>
#include <shell/cc-panel.h>

#define MATE_DESKTOP_USE_UNSTABLE_API
#include <libmate-desktop/mate-rr.h>
#include <libmate-desktop/mate-rr-config.h>

typedef struct
{
    CcPanel parent_instance;
    MateRRScreen *screen;
    MateRRConfig *draft;
    MateRROutputInfo *selected;
    GtkComboBoxText *monitor;
    GtkComboBoxText *mode;
    GtkComboBoxText *rotation;
    GtkSpinButton *x;
    GtkSpinButton *y;
    GtkToggleButton *active;
    GtkToggleButton *primary;
    GtkToggleButton *mirror;
    GtkWidget *apply;
    GtkLabel *status;
    gboolean loading;
    gboolean testing;
} CcDisplayMatePanel;

typedef CcPanelClass CcDisplayMatePanelClass;

G_DEFINE_TYPE (CcDisplayMatePanel, cc_display_mate_panel, CC_TYPE_PANEL)

static const MateRRRotation orientations[] = {
    MATE_RR_ROTATION_0, MATE_RR_ROTATION_90, MATE_RR_ROTATION_270, MATE_RR_ROTATION_180
};

static MateRROutput *
get_output (CcDisplayMatePanel *self, MateRROutputInfo *info)
{
    return mate_rr_screen_get_output_by_name (self->screen, mate_rr_output_info_get_name (info));
}

static void
save_controls (CcDisplayMatePanel *self)
{
    MateRROutputInfo *selected = self->selected;
    const char *id = gtk_combo_box_get_active_id (GTK_COMBO_BOX (self->mode));
    int orientation = gtk_combo_box_get_active (GTK_COMBO_BOX (self->rotation));
    int width, height, rate;

    if (!selected)
        return;

    mate_rr_output_info_set_active (selected, gtk_toggle_button_get_active (self->active));
    if (id && sscanf (id, "%dx%d@%d", &width, &height, &rate) == 3)
    {
        mate_rr_output_info_set_geometry (selected, gtk_spin_button_get_value_as_int (self->x),
                                         gtk_spin_button_get_value_as_int (self->y), width, height);
        mate_rr_output_info_set_refresh_rate (selected, rate);
    }
    if (orientation >= 0 && orientation < (int) G_N_ELEMENTS (orientations))
        mate_rr_output_info_set_rotation (selected, orientations[orientation]);

    if (gtk_toggle_button_get_active (self->primary))
    {
        MateRROutputInfo **outputs = mate_rr_config_get_outputs (self->draft);
        for (gsize i = 0; outputs[i]; i++)
            mate_rr_output_info_set_primary (outputs[i], outputs[i] == selected);
    }
    else
        mate_rr_output_info_set_primary (selected, FALSE);
}

static void
select_monitor (CcDisplayMatePanel *self)
{
    const char *id = gtk_combo_box_get_active_id (GTK_COMBO_BOX (self->monitor));
    MateRROutputInfo **outputs = mate_rr_config_get_outputs (self->draft);

    self->selected = NULL;
    gtk_combo_box_text_remove_all (self->mode);
    for (gsize i = 0; outputs[i]; i++)
    {
        if (id && g_str_equal (id, mate_rr_output_info_get_name (outputs[i])))
        {
            self->selected = outputs[i];
            break;
        }
    }
    if (!self->selected)
        return;

    MateRROutput *output = get_output (self, self->selected);
    if (!output)
        return;

    MateRRMode **modes = mate_rr_output_list_modes (output);
    int x, y, width, height;
    int rate = mate_rr_output_info_get_refresh_rate (self->selected);
    mate_rr_output_info_get_geometry (self->selected, &x, &y, &width, &height);

    g_autofree char *current = g_strdup_printf ("%dx%d@%d", width, height, rate);
    for (gsize i = 0; modes && modes[i]; i++)
    {
        unsigned mode_width = mate_rr_mode_get_width (modes[i]);
        unsigned mode_height = mate_rr_mode_get_height (modes[i]);
        int hz = mate_rr_mode_get_freq (modes[i]);
        g_autofree char *mode_id = g_strdup_printf ("%ux%u@%d", mode_width, mode_height, hz);
        g_autofree char *label = g_strdup_printf (_("%u × %u (%d Hz)"), mode_width, mode_height, hz);
        gtk_combo_box_text_append (self->mode, mode_id, label);
    }

    if (!gtk_combo_box_set_active_id (GTK_COMBO_BOX (self->mode), current))
        gtk_combo_box_set_active (GTK_COMBO_BOX (self->mode), 0);
    gtk_spin_button_set_value (self->x, x);
    gtk_spin_button_set_value (self->y, y);
    gtk_toggle_button_set_active (self->active, mate_rr_output_info_is_active (self->selected));
    gtk_toggle_button_set_active (self->primary, mate_rr_output_info_get_primary (self->selected));
    gtk_combo_box_set_active (GTK_COMBO_BOX (self->rotation), 0);
    for (gsize i = 0; i < G_N_ELEMENTS (orientations); i++)
    {
        if (orientations[i] == mate_rr_output_info_get_rotation (self->selected))
            gtk_combo_box_set_active (GTK_COMBO_BOX (self->rotation), i);
    }
}

static void
monitor_changed (CcDisplayMatePanel *self)
{
    if (self->loading)
        return;

    save_controls (self);
    select_monitor (self);
}

static void
load_current (CcDisplayMatePanel *self)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *selected = g_strdup (gtk_combo_box_get_active_id (GTK_COMBO_BOX (self->monitor)));
    MateRRConfig *current = mate_rr_config_new_current (self->screen, &error);

    if (!current)
    {
        gtk_widget_set_sensitive (self->apply, FALSE);
        gtk_label_set_text (self->status, error ? error->message : _("Could not configure displays."));
        return;
    }

    self->selected = NULL;
    g_clear_object (&self->draft);
    self->draft = current;
    self->loading = TRUE;
    gtk_combo_box_text_remove_all (self->monitor);
    MateRROutputInfo **outputs = mate_rr_config_get_outputs (current);
    unsigned connected = 0;
    for (gsize i = 0; outputs[i]; i++)
    {
        if (mate_rr_output_info_is_connected (outputs[i]))
        {
            const char *name = mate_rr_output_info_get_name (outputs[i]);
            const char *label = mate_rr_output_info_get_display_name (outputs[i]);
            gtk_combo_box_text_append (self->monitor, name, label ? label : name);
            connected++;
        }
    }

    if (!selected || !gtk_combo_box_set_active_id (GTK_COMBO_BOX (self->monitor), selected))
        gtk_combo_box_set_active (GTK_COMBO_BOX (self->monitor), 0);
    gtk_toggle_button_set_active (self->mirror, mate_rr_config_get_clone (current));
    gtk_widget_set_sensitive (GTK_WIDGET (self->mirror), connected > 1);
    gtk_widget_set_sensitive (self->apply, connected > 0);
    select_monitor (self);
    self->loading = FALSE;
}

static void
screen_changed (CcDisplayMatePanel *self)
{
    if (!self->testing)
        load_current (self);
}

static gboolean
revert_display (gpointer dialog)
{
    gtk_dialog_response (GTK_DIALOG (dialog), GTK_RESPONSE_CANCEL);
    return G_SOURCE_REMOVE;
}

static void
apply_display (CcDisplayMatePanel *self)
{
    g_autoptr(GError) error = NULL;
    MateRRConfig *previous;
    gboolean mirror;
    gboolean active = FALSE;

    if (!self->selected || self->testing)
        return;

    save_controls (self);
    mirror = gtk_toggle_button_get_active (self->mirror);
    mate_rr_config_set_clone (self->draft, mirror);
    MateRROutputInfo **outputs = mate_rr_config_get_outputs (self->draft);
    for (gsize i = 0; outputs[i]; i++)
    {
        if (mirror && mate_rr_output_info_is_connected (outputs[i]))
        {
            int x, y, width, height;
            mate_rr_output_info_get_geometry (self->selected, &x, &y, &width, &height);
            mate_rr_output_info_set_active (outputs[i], TRUE);
            mate_rr_output_info_set_geometry (outputs[i], 0, 0, width, height);
            mate_rr_output_info_set_rotation (outputs[i], MATE_RR_ROTATION_0);
        }
        active |= mate_rr_output_info_is_active (outputs[i]);
    }

    if (!active)
    {
        gtk_label_set_text (self->status, _("Keep at least one monitor enabled."));
        return;
    }

    mate_rr_config_sanitize (self->draft);
    mate_rr_config_ensure_primary (self->draft);
    if (!mate_rr_config_applicable (self->draft, self->screen, &error))
    {
        gtk_label_set_text (self->status, error ? error->message : _("Could not configure displays."));
        return;
    }

    previous = mate_rr_config_new_current (self->screen, &error);
    if (!previous)
    {
        gtk_label_set_text (self->status, error ? error->message : _("Could not configure displays."));
        return;
    }

    self->testing = TRUE;
    if (mate_rr_config_apply_with_time (self->draft, self->screen, GDK_CURRENT_TIME, &error))
    {
        GtkWidget *parent = gtk_widget_get_toplevel (GTK_WIDGET (self));
        GtkWidget *dialog = gtk_message_dialog_new (GTK_IS_WINDOW (parent) ? GTK_WINDOW (parent) : NULL,
                                                    GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                                                    GTK_BUTTONS_NONE, "%s", _("Keep these display settings?"));
        gtk_message_dialog_format_secondary_text (GTK_MESSAGE_DIALOG (dialog), "%s",
                                                   _("The previous settings will return in 15 seconds."));
        gtk_dialog_add_buttons (GTK_DIALOG (dialog), _("_Revert"), GTK_RESPONSE_CANCEL,
                                _("_Keep"), GTK_RESPONSE_ACCEPT, NULL);
        gtk_dialog_set_default_response (GTK_DIALOG (dialog), GTK_RESPONSE_CANCEL);
        guint timer = g_timeout_add_seconds (15, revert_display, dialog);
        GtkResponseType response = gtk_dialog_run (GTK_DIALOG (dialog));
        if (g_main_context_find_source_by_id (NULL, timer))
            g_source_remove (timer);
        gtk_widget_destroy (dialog);

        if (response == GTK_RESPONSE_ACCEPT)
        {
            if (!mate_rr_config_save (self->draft, &error))
            {
                mate_rr_config_apply_with_time (previous, self->screen, GDK_CURRENT_TIME, NULL);
            }
        }
        else
            mate_rr_config_apply_with_time (previous, self->screen, GDK_CURRENT_TIME, &error);
    }
    g_object_unref (previous);
    self->testing = FALSE;
    load_current (self);
    gtk_label_set_text (self->status, error ? error->message : "");
}

static void
detect_displays (CcDisplayMatePanel *self)
{
    g_autoptr(GError) error = NULL;

    if (!mate_rr_screen_refresh (self->screen, &error) && error)
        gtk_label_set_text (self->status, error ? error->message : _("Could not configure displays."));
    else
        load_current (self);
}

static void
add_row (GtkGrid *grid, int index, const char *text, GtkWidget *control)
{
    GtkWidget *label = gtk_label_new_with_mnemonic (text);

    gtk_widget_set_halign (label, GTK_ALIGN_START);
    gtk_label_set_mnemonic_widget (GTK_LABEL (label), control);
    gtk_widget_set_hexpand (control, TRUE);
    gtk_grid_attach (grid, label, 0, index, 1, 1);
    gtk_grid_attach (grid, control, 1, index, 1, 1);
}

static gboolean
map_scale (GValue *value, GVariant *variant, gpointer user_data)
{
    g_value_set_boolean (value, g_variant_get_int32 (variant) == 2);
    return TRUE;
}

static GVariant *
store_scale (const GValue *value, const GVariantType *type, gpointer user_data)
{
    return g_variant_new_int32 (g_value_get_boolean (value) ? 2 : 1);
}

static void
add_mate_setting (GtkGrid *grid, int row, const char *label,
                  const char *schema_id, const char *key, gboolean scale)
{
    GSettingsSchemaSource *source = g_settings_schema_source_get_default ();
    g_autoptr(GSettingsSchema) schema =
        source ? g_settings_schema_source_lookup (source, schema_id, TRUE) : NULL;

    if (!schema || !g_settings_schema_has_key (schema, key))
        return;

    g_autoptr(GSettings) settings = g_settings_new_full (schema, NULL, NULL);
    GtkWidget *checkbox = gtk_check_button_new_with_mnemonic (label);
    if (scale)
        g_settings_bind_with_mapping (settings, key, checkbox, "active",
                                      G_SETTINGS_BIND_DEFAULT, map_scale, store_scale,
                                      NULL, NULL);
    else
        g_settings_bind (settings, key, checkbox, "active", G_SETTINGS_BIND_DEFAULT);
    gtk_grid_attach (grid, checkbox, 1, row, 1, 1);
}

static void
cc_display_mate_panel_dispose (GObject *object)
{
    CcDisplayMatePanel *self = (CcDisplayMatePanel *) object;

    g_clear_object (&self->draft);
    g_clear_object (&self->screen);
    G_OBJECT_CLASS (cc_display_mate_panel_parent_class)->dispose (object);
}

static void
cc_display_mate_panel_class_init (CcDisplayMatePanelClass *klass)
{
    G_OBJECT_CLASS (klass)->dispose = cc_display_mate_panel_dispose;
}

static void
cc_display_mate_panel_init (CcDisplayMatePanel *self)
{
    GtkWidget *outer = gtk_box_new (GTK_ORIENTATION_VERTICAL, 16);
    GtkGrid *grid = GTK_GRID (gtk_grid_new ());
    GtkWidget *actions = gtk_button_box_new (GTK_ORIENTATION_HORIZONTAL);
    GtkWidget *detect = gtk_button_new_with_mnemonic (_("_Detect displays"));
    g_autoptr(GError) error = NULL;

    gtk_container_set_border_width (GTK_CONTAINER (outer), 24);
    gtk_grid_set_row_spacing (grid, 10);
    gtk_grid_set_column_spacing (grid, 16);
    gtk_container_add (GTK_CONTAINER (self), outer);
    gtk_box_pack_start (GTK_BOX (outer), GTK_WIDGET (grid), FALSE, FALSE, 0);
    self->monitor = GTK_COMBO_BOX_TEXT (gtk_combo_box_text_new ());
    self->mode = GTK_COMBO_BOX_TEXT (gtk_combo_box_text_new ());
    self->rotation = GTK_COMBO_BOX_TEXT (gtk_combo_box_text_new ());
    gtk_combo_box_text_append_text (self->rotation, _("Normal"));
    gtk_combo_box_text_append_text (self->rotation, _("Left"));
    gtk_combo_box_text_append_text (self->rotation, _("Right"));
    gtk_combo_box_text_append_text (self->rotation, _("Upside-down"));
    self->x = GTK_SPIN_BUTTON (gtk_spin_button_new_with_range (0, 32767, 1));
    self->y = GTK_SPIN_BUTTON (gtk_spin_button_new_with_range (0, 32767, 1));
    self->active = GTK_TOGGLE_BUTTON (gtk_check_button_new_with_mnemonic (_("_Enabled")));
    self->primary = GTK_TOGGLE_BUTTON (gtk_check_button_new_with_mnemonic (_("_Primary monitor")));
    self->mirror = GTK_TOGGLE_BUTTON (gtk_check_button_new_with_mnemonic (_("_Mirror displays")));

    add_row (grid, 0, _("_Monitor"), GTK_WIDGET (self->monitor));
    add_row (grid, 1, _("_Resolution and refresh rate"), GTK_WIDGET (self->mode));
    add_row (grid, 2, _("Ro_tation"), GTK_WIDGET (self->rotation));
    add_row (grid, 3, _("_Horizontal position"), GTK_WIDGET (self->x));
    add_row (grid, 4, _("_Vertical position"), GTK_WIDGET (self->y));
    gtk_grid_attach (grid, GTK_WIDGET (self->active), 1, 5, 1, 1);
    gtk_grid_attach (grid, GTK_WIDGET (self->primary), 1, 6, 1, 1);
    gtk_grid_attach (grid, GTK_WIDGET (self->mirror), 1, 7, 1, 1);
    add_mate_setting (grid, 8, _("_Show monitors in the panel"),
                      "org.mate.SettingsDaemon.plugins.xrandr", "show-notification-icon", FALSE);
    add_mate_setting (grid, 9, _("Enable _compositing"),
                      "org.mate.Marco.general", "compositing-manager", FALSE);
    add_mate_setting (grid, 10, _("Use _200% scaling"),
                      "org.mate.interface", "window-scaling-factor", TRUE);
    self->apply = gtk_button_new_with_mnemonic (_("_Apply"));
    gtk_button_box_set_layout (GTK_BUTTON_BOX (actions), GTK_BUTTONBOX_END);
    gtk_container_add (GTK_CONTAINER (actions), detect);
    gtk_container_add (GTK_CONTAINER (actions), self->apply);
    gtk_box_pack_start (GTK_BOX (outer), actions, FALSE, FALSE, 0);
    self->status = GTK_LABEL (gtk_label_new (""));
    gtk_label_set_line_wrap (self->status, TRUE);
    gtk_box_pack_start (GTK_BOX (outer), GTK_WIDGET (self->status), FALSE, FALSE, 0);
    gtk_widget_show_all (outer);

    GdkScreen *screen = gtk_widget_get_screen (GTK_WIDGET (self));
    if (GDK_IS_X11_SCREEN (screen))
        self->screen = mate_rr_screen_new (screen, &error);
    if (!self->screen)
    {
        gtk_widget_set_sensitive (GTK_WIDGET (grid), FALSE);
        gtk_widget_set_sensitive (actions, FALSE);
        gtk_label_set_text (self->status, error ? error->message : _("MATE display settings require X11."));
        return;
    }

    g_signal_connect_swapped (self->monitor, "changed", G_CALLBACK (monitor_changed), self);
    g_signal_connect_swapped (detect, "clicked", G_CALLBACK (detect_displays), self);
    g_signal_connect_swapped (self->apply, "clicked", G_CALLBACK (apply_display), self);
    g_signal_connect_object (self->screen, "changed", G_CALLBACK (screen_changed), self, G_CONNECT_SWAPPED);
    load_current (self);
}
