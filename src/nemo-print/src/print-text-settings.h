/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NEMO_PRINT_TEXT_SETTINGS_H
#define NEMO_PRINT_TEXT_SETTINGS_H

#include <gtk/gtk.h>

typedef struct {
    char *body_font;
    char *header_font;
    char *footer_font;
    char *header;
    char *footer;
    unsigned line_spacing;
    unsigned page_number_format;
    PangoAlignment page_number_alignment;
    gboolean show_page_number;
} NemoPrintTextSettings;

#define NEMO_PRINT_DEFAULT_BODY_FONT "Sans 12"
#define NEMO_PRINT_DEFAULT_MARGIN_FONT "Sans 10"

void nemo_print_text_settings_clear (NemoPrintTextSettings *settings);
G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (NemoPrintTextSettings, nemo_print_text_settings_clear)

GtkWidget *nemo_print_text_settings_widget (const NemoPrintTextSettings *settings);
void nemo_print_text_settings_apply (NemoPrintTextSettings *settings, GtkWidget *widget);
double nemo_print_text_line_spacing (const NemoPrintTextSettings *settings);
char *nemo_print_text_page_number (const NemoPrintTextSettings *settings, int page, int total);

#endif
