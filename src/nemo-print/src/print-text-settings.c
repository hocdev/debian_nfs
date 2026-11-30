/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "print-text-settings.h"

#include <glib/gi18n.h>

static const char *const spacing_labels[] = { N_("None"), N_("Single"), N_("1.5 Single"), N_("Double") };
static const double spacing_mm[] = { 0, 2, 3, 4 };
static const char *const alignment_labels[] = { N_("Align left"), N_("Align center"), N_("Align right") };
static const char *const number_labels[] = { "1/2", "1", N_("Page 1 of 2") };

static void
attach_control (GtkWidget *grid, int row, const char *key, const char *label, GtkWidget *control)
{
    GtkWidget *prompt = gtk_label_new_with_mnemonic (label);
    gtk_label_set_mnemonic_widget (GTK_LABEL (prompt), control);
    gtk_widget_set_halign (prompt, GTK_ALIGN_START);
    gtk_grid_attach (GTK_GRID (grid), prompt, 0, row, 1, 1);
    gtk_grid_attach (GTK_GRID (grid), control, 1, row, 1, 1);
    g_object_set_data (G_OBJECT (grid), key, control);
}

static GtkWidget *
entry_with_text (const char *text)
{
    GtkWidget *entry = gtk_entry_new ();
    gtk_entry_set_text (GTK_ENTRY (entry), text != NULL ? text : "");
    return entry;
}

static GtkWidget *
combo_with_labels (const char *const *labels, unsigned count, int selection)
{
    GtkWidget *combo = gtk_combo_box_text_new ();
    for (unsigned i = 0; i < count; i++) {
        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (combo), _(labels[i]));
    }
    gtk_combo_box_set_active (GTK_COMBO_BOX (combo), selection);
    return combo;
}

static void
number_controls_changed (GtkToggleButton *show, GtkWidget *grid)
{
    gboolean enabled = gtk_toggle_button_get_active (show);
    gtk_widget_set_sensitive (g_object_get_data (G_OBJECT (grid), "number-alignment"), enabled);
    gtk_widget_set_sensitive (g_object_get_data (G_OBJECT (grid), "number-format"), enabled);
}

GtkWidget *
nemo_print_text_settings_widget (const NemoPrintTextSettings *settings)
{
    GtkWidget *grid = gtk_grid_new ();
    gtk_container_set_border_width (GTK_CONTAINER (grid), 12);
    gtk_grid_set_row_spacing (GTK_GRID (grid), 8);
    gtk_grid_set_column_spacing (GTK_GRID (grid), 16);

    attach_control (grid, 0, "body-font", _("_Main font:"),
        gtk_font_button_new_with_font (settings->body_font != NULL ? settings->body_font : NEMO_PRINT_DEFAULT_BODY_FONT));
    attach_control (grid, 1, "header-font", _("_Header font:"),
        gtk_font_button_new_with_font (settings->header_font != NULL ? settings->header_font : NEMO_PRINT_DEFAULT_MARGIN_FONT));
    attach_control (grid, 2, "footer-font", _("_Footer font:"),
        gtk_font_button_new_with_font (settings->footer_font != NULL ? settings->footer_font : NEMO_PRINT_DEFAULT_MARGIN_FONT));
    attach_control (grid, 3, "line-spacing", _("_Line space:"),
        combo_with_labels (spacing_labels, G_N_ELEMENTS (spacing_labels), settings->line_spacing));
    attach_control (grid, 4, "header-text", _("Page _header:"), entry_with_text (settings->header));
    attach_control (grid, 5, "footer-text", _("Page _footer:"), entry_with_text (settings->footer));

    GtkWidget *show = gtk_check_button_new ();
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (show), settings->show_page_number);
    attach_control (grid, 6, "show-number", _("_Show page number:"), show);
    attach_control (grid, 7, "number-alignment", _("Page number _position:"),
        combo_with_labels (alignment_labels, G_N_ELEMENTS (alignment_labels), settings->page_number_alignment));
    attach_control (grid, 8, "number-format", _("Pa_ge number format:"),
        combo_with_labels (number_labels, G_N_ELEMENTS (number_labels), settings->page_number_format));

    g_signal_connect (show, "toggled", G_CALLBACK (number_controls_changed), grid);
    number_controls_changed (GTK_TOGGLE_BUTTON (show), grid);
    gtk_widget_show_all (grid);
    return grid;
}

void
nemo_print_text_settings_clear (NemoPrintTextSettings *settings)
{
    g_clear_pointer (&settings->body_font, g_free);
    g_clear_pointer (&settings->header_font, g_free);
    g_clear_pointer (&settings->footer_font, g_free);
    g_clear_pointer (&settings->header, g_free);
    g_clear_pointer (&settings->footer, g_free);
}

static unsigned
read_combo (GtkWidget *widget, const char *key, unsigned count)
{
    GtkComboBox *combo = g_object_get_data (G_OBJECT (widget), key);
    int active = gtk_combo_box_get_active (combo);
    return active >= 0 && (unsigned) active < count ? active : 0;
}

void
nemo_print_text_settings_apply (NemoPrintTextSettings *settings, GtkWidget *widget)
{
    nemo_print_text_settings_clear (settings);
    settings->body_font = gtk_font_chooser_get_font (g_object_get_data (G_OBJECT (widget), "body-font"));
    settings->header_font = gtk_font_chooser_get_font (g_object_get_data (G_OBJECT (widget), "header-font"));
    settings->footer_font = gtk_font_chooser_get_font (g_object_get_data (G_OBJECT (widget), "footer-font"));
    settings->header = g_strdup (gtk_entry_get_text (g_object_get_data (G_OBJECT (widget), "header-text")));
    settings->footer = g_strdup (gtk_entry_get_text (g_object_get_data (G_OBJECT (widget), "footer-text")));
    settings->line_spacing = read_combo (widget, "line-spacing", G_N_ELEMENTS (spacing_labels));
    settings->page_number_alignment = read_combo (widget, "number-alignment", G_N_ELEMENTS (alignment_labels));
    settings->page_number_format = read_combo (widget, "number-format", G_N_ELEMENTS (number_labels));
    settings->show_page_number = gtk_toggle_button_get_active (g_object_get_data (G_OBJECT (widget), "show-number"));
}

double
nemo_print_text_line_spacing (const NemoPrintTextSettings *settings)
{
    return spacing_mm[settings->line_spacing] * 72 / 25.4;
}

char *
nemo_print_text_page_number (const NemoPrintTextSettings *settings, int page, int total)
{
    switch (settings->page_number_format) {
    case 1:
        return g_strdup_printf ("%d", page);
    case 2:
        return g_strdup_printf (_("Page %d of %d"), page, total);
    default:
        return g_strdup_printf ("%d/%d", page, total);
    }
}
