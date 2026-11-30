/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <gtk/gtkunixprint.h>
#include <errno.h>
#include <locale.h>
#include <pango/pangocairo.h>
#include <poppler.h>
#include <stdlib.h>
#include <string.h>

#include "print-preview.h"
#include "print-text-settings.h"

typedef enum {
    SOURCE_TEXT,
    SOURCE_PDF,
    SOURCE_IMAGE,
} SourceKind;

typedef struct {
    SourceKind kind;
    char *title;
    union {
        char *text;
        PopplerDocument *pdf;
        GdkPixbuf *image;
    };
    PangoLayout *layout;
    GArray *text_lines;
    int text_page_count;
    double text_top;
    double text_height;
} PrintSource;

typedef struct {
    PangoLayoutLine *line;
    int x;
    int baseline;
} TextLine;

typedef struct {
    PrintSource *source;
    int first;
    int count;
    int top;
    int number;
} PrintPage;

typedef struct {
    const char *name;
    int columns;
    int rows;
    double width_mm;
    double height_mm;
} PhotoLayout;

static const PhotoLayout photo_layouts[] = {
    { "Whole page", 1, 1, 0, 0 },
    { "20 × 25 cm", 1, 1, 200, 250 },
    { "13 × 18 cm", 1, 2, 180, 130 },
    { "10 × 15 cm", 1, 2, 150, 100 },
    { "9 × 13 cm", 2, 2, 90, 130 },
    { "Wallet", 3, 3, 0, 0 },
    { "Contact sheet", 5, 7, 0, 0 },
};

static const struct {
    const char *label;
    GtkPrintQuality quality;
} photo_qualities[] = {
    { N_("Low quality"), GTK_PRINT_QUALITY_LOW },
    { N_("Normal quality"), GTK_PRINT_QUALITY_NORMAL },
    { N_("High quality"), GTK_PRINT_QUALITY_HIGH },
    { N_("Draft quality"), GTK_PRINT_QUALITY_DRAFT },
};

typedef struct {
    int columns;
    int rows;
    double cell_width;
    double cell_height;
    double gap;
    double x;
    double y;
} PhotoGrid;

typedef struct {
    GPtrArray *sources;
    GArray *pages;
    unsigned photo_format;
    GtkPrintQuality photo_quality;
    gboolean fill_photo;
    gboolean has_images;
    gboolean has_text;
    gboolean separate_documents;
    NemoPrintTextSettings *text_settings;
} PrintJob;

static void
print_source_free (gpointer data)
{
    PrintSource *source = data;

    switch (source->kind) {
    case SOURCE_TEXT:
        g_free (source->text);
        g_clear_pointer (&source->text_lines, g_array_unref);
        g_clear_object (&source->layout);
        break;
    case SOURCE_PDF:
        g_object_unref (source->pdf);
        break;
    case SOURCE_IMAGE:
        g_object_unref (source->image);
        break;
    }
    g_free (source->title);
    g_free (source);
}

static PrintSource *
load_source (GFile *file, GError **error)
{
    g_autoptr(GFileInfo) info = g_file_query_info (
        file, G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE, G_FILE_QUERY_INFO_NONE, NULL, error);

    if (info == NULL) {
        return NULL;
    }

    const char *type = g_file_info_get_content_type (info);
    if (type == NULL) {
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Unknown file type.");
        return NULL;
    }

    g_autofree char *mime = g_content_type_get_mime_type (type);
    if (g_content_type_is_a (type, "application/pdf")) {
        PopplerDocument *pdf = poppler_document_new_from_gfile (file, NULL, NULL, error);
        if (pdf == NULL) {
            return NULL;
        }
        if (poppler_document_get_n_pages (pdf) == 0) {
            g_object_unref (pdf);
            g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "The PDF has no pages.");
            return NULL;
        }
        PrintSource *source = g_new0 (PrintSource, 1);
        source->kind = SOURCE_PDF;
        source->pdf = pdf;
        return source;
    }

    if (mime != NULL && g_str_has_prefix (mime, "image/")) {
        g_autoptr(GFileInputStream) stream = g_file_read (file, NULL, error);
        if (stream == NULL) {
            return NULL;
        }
        g_autoptr(GdkPixbuf) loaded = gdk_pixbuf_new_from_stream (G_INPUT_STREAM (stream), NULL, error);
        if (loaded == NULL) {
            return NULL;
        }
        PrintSource *source = g_new0 (PrintSource, 1);
        source->kind = SOURCE_IMAGE;
        source->image = gdk_pixbuf_apply_embedded_orientation (loaded);
        return source;
    }

    if (g_content_type_is_a (type, "text/plain") ||
        (mime != NULL && g_str_has_prefix (mime, "text/"))) {
        g_autofree char *bytes = NULL;
        gsize length;

        if (!g_file_load_contents (file, NULL, &bytes, &length, NULL, error)) {
            return NULL;
        }
        PrintSource *source = g_new0 (PrintSource, 1);
        source->kind = SOURCE_TEXT;
        /* Skip an optional UTF-8 BOM. Pango expects well-formed UTF-8. */
        gsize start = length >= 3 && memcmp (bytes, "\357\273\277", 3) == 0 ? 3 : 0;
        source->text = g_utf8_make_valid (bytes + start, length - start);
        return source;
    }

    g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                 "Printing this file type is unsupported (%s).", type);
    return NULL;
}

static void
set_layout_font (PangoLayout *layout, const char *font)
{
    PangoFontDescription *description = pango_font_description_from_string (font);
    pango_layout_set_font_description (layout, description);
    pango_font_description_free (description);
}

static double
layout_height (PangoLayout *layout)
{
    int height = 0;
    if (layout != NULL) {
        pango_layout_get_size (layout, NULL, &height);
    }
    return (double) height / PANGO_SCALE;
}

static PangoLayout *
create_margin_layout (GtkPrintContext *context, const char *text, const char *font, PangoAlignment alignment)
{
    if (text == NULL || *text == '\0') {
        return NULL;
    }

    PangoLayout *layout = gtk_print_context_create_pango_layout (context);
    set_layout_font (layout, font != NULL ? font : NEMO_PRINT_DEFAULT_MARGIN_FONT);
    pango_layout_set_width (layout, gtk_print_context_get_width (context) * PANGO_SCALE);
    pango_layout_set_single_paragraph_mode (layout, TRUE);
    pango_layout_set_ellipsize (layout, PANGO_ELLIPSIZE_END);
    pango_layout_set_alignment (layout, alignment);
    pango_layout_set_text (layout, text, -1);
    return layout;
}

static void
paginate_text (PrintSource *source, GtkPrintContext *context, PrintJob *job)
{
    const NemoPrintTextSettings *settings = job->text_settings;
    g_autoptr(PangoLayout) header = create_margin_layout (context, settings->header, settings->header_font, PANGO_ALIGN_LEFT);
    g_autoptr(PangoLayout) footer = create_margin_layout (context, settings->footer, settings->footer_font, PANGO_ALIGN_LEFT);
    g_autoptr(PangoLayout) number = create_margin_layout (
        context, settings->show_page_number ? "0" : NULL, settings->footer_font, settings->page_number_alignment);

    source->text_top = header != NULL ? layout_height (header) + 6 : 0;
    double bottom = layout_height (footer) + layout_height (number);
    if (footer != NULL || number != NULL) {
        bottom += 6;
    }
    source->text_height = MAX (0.0, gtk_print_context_get_height (context) - bottom - source->text_top);
    int available_height = source->text_height * PANGO_SCALE;

    g_clear_pointer (&source->text_lines, g_array_unref);
    g_clear_object (&source->layout);
    source->layout = gtk_print_context_create_pango_layout (context);
    source->text_lines = g_array_new (FALSE, FALSE, sizeof (TextLine));
    set_layout_font (source->layout, settings->body_font != NULL ? settings->body_font : NEMO_PRINT_DEFAULT_BODY_FONT);
    pango_layout_set_spacing (source->layout, nemo_print_text_line_spacing (settings) * PANGO_SCALE);
    pango_layout_set_text (source->layout, source->text, -1);
    pango_layout_set_width (source->layout, gtk_print_context_get_width (context) * PANGO_SCALE);
    pango_layout_set_wrap (source->layout, PANGO_WRAP_WORD_CHAR);

    PangoLayoutIter *iterator = pango_layout_get_iter (source->layout);
    PrintPage page = { .source = source, .number = 1 };

    do {
        int top, bottom;
        PangoRectangle logical;
        pango_layout_iter_get_line_yrange (iterator, &top, &bottom);
        pango_layout_iter_get_line_extents (iterator, NULL, &logical);

        if (page.count != 0 && bottom - page.top > available_height) {
            g_array_append_val (job->pages, page);
            page.number++;
            page.first += page.count;
            page.count = 0;
        }
        if (page.count == 0) {
            page.top = top;
        }

        TextLine line = {
            .line = pango_layout_iter_get_line_readonly (iterator),
            .x = logical.x,
            .baseline = pango_layout_iter_get_baseline (iterator),
        };
        g_array_append_val (source->text_lines, line);
        page.count++;
    } while (pango_layout_iter_next_line (iterator));

    pango_layout_iter_free (iterator);
    source->text_page_count = page.number;
    g_array_append_val (job->pages, page);
}

static PhotoGrid
get_photo_grid (const PrintJob *job, GtkPrintContext *context)
{
    const PhotoLayout *layout = &photo_layouts[job->photo_format];
    double width = gtk_print_context_get_width (context);
    double height = gtk_print_context_get_height (context);
    PhotoGrid grid = {
        .columns = layout->columns,
        .rows = layout->rows,
        .gap = 6,
    };
    double target_width = layout->width_mm * 72 / 25.4;
    double target_height = layout->height_mm * 72 / 25.4;

    if (width > height) {
        grid.columns = layout->rows;
        grid.rows = layout->columns;
        target_width = layout->height_mm * 72 / 25.4;
        target_height = layout->width_mm * 72 / 25.4;
    }

    grid.gap = MIN (grid.gap, MIN (width / (2 * grid.columns), height / (2 * grid.rows)));
    grid.cell_width = (width - (grid.columns - 1) * grid.gap) / grid.columns;
    grid.cell_height = (height - (grid.rows - 1) * grid.gap) / grid.rows;

    if (target_width > 0 && target_height > 0) {
        double scale = MIN (1.0, MIN (grid.cell_width / target_width, grid.cell_height / target_height));
        grid.cell_width = target_width * scale;
        grid.cell_height = target_height * scale;
    }

    grid.x = (width - grid.columns * grid.cell_width - (grid.columns - 1) * grid.gap) / 2;
    grid.y = (height - grid.rows * grid.cell_height - (grid.rows - 1) * grid.gap) / 2;
    return grid;
}

static void
begin_print (GtkPrintOperation *operation, GtkPrintContext *context, gpointer data)
{
    PrintJob *job = data;
    g_array_set_size (job->pages, 0);

    PhotoGrid grid = get_photo_grid (job, context);
    for (guint i = 0; i < job->sources->len; i++) {
        PrintSource *source = g_ptr_array_index (job->sources, i);

        if (source->kind == SOURCE_TEXT) {
            paginate_text (source, context, job);
        } else if (source->kind == SOURCE_IMAGE) {
            PrintPage page = { .source = source, .first = i, .count = 1 };
            int capacity = grid.columns * grid.rows;
            while (page.count < capacity && i + 1 < job->sources->len &&
                   ((PrintSource *) g_ptr_array_index (job->sources, i + 1))->kind == SOURCE_IMAGE) {
                i++;
                page.count++;
            }
            g_array_append_val (job->pages, page);
        } else {
            int count = poppler_document_get_n_pages (source->pdf);
            for (int j = 0; j < count; j++) {
                PrintPage page = { .source = source, .first = j };
                g_array_append_val (job->pages, page);
            }
        }
    }
    gtk_print_operation_set_n_pages (operation, job->pages->len);
}

static void
fit_page (GtkPrintContext *context, double width, double height)
{
    cairo_t *cr = gtk_print_context_get_cairo_context (context);
    double available_width = gtk_print_context_get_width (context);
    double available_height = gtk_print_context_get_height (context);
    double scale = MIN (available_width / width, available_height / height);

    cairo_translate (cr, (available_width - width * scale) / 2,
                         (available_height - height * scale) / 2);
    cairo_scale (cr, scale, scale);
}

static void
draw_photos (const PrintJob *job, GtkPrintContext *context, const PrintPage *page)
{
    PhotoGrid grid = get_photo_grid (job, context);
    cairo_t *cr = gtk_print_context_get_cairo_context (context);

    for (int i = 0; i < page->count; i++) {
        PrintSource *photo = g_ptr_array_index (job->sources, page->first + i);
        double width = gdk_pixbuf_get_width (photo->image);
        double height = gdk_pixbuf_get_height (photo->image);
        double width_scale = grid.cell_width / width;
        double height_scale = grid.cell_height / height;
        double scale = job->fill_photo ? MAX (width_scale, height_scale) : MIN (width_scale, height_scale);

        cairo_save (cr);
        cairo_translate (cr, grid.x + (i % grid.columns) * (grid.cell_width + grid.gap),
                             grid.y + (i / grid.columns) * (grid.cell_height + grid.gap));
        cairo_rectangle (cr, 0, 0, grid.cell_width, grid.cell_height);
        cairo_clip (cr);
        cairo_translate (cr, (grid.cell_width - width * scale) / 2,
                             (grid.cell_height - height * scale) / 2);
        cairo_scale (cr, scale, scale);
        gdk_cairo_set_source_pixbuf (cr, photo->image, 0, 0);
        cairo_paint (cr);
        cairo_restore (cr);
    }
}

static void
draw_margin_layout (cairo_t *cr, PangoLayout *layout, double y)
{
    if (layout != NULL) {
        cairo_move_to (cr, 0, y);
        pango_cairo_show_layout (cr, layout);
    }
}

static void
draw_text (const PrintJob *job, GtkPrintContext *context, const PrintPage *page)
{
    const NemoPrintTextSettings *settings = job->text_settings;
    PrintSource *source = page->source;
    cairo_t *cr = gtk_print_context_get_cairo_context (context);
    g_autofree char *page_number = settings->show_page_number ?
        nemo_print_text_page_number (settings, page->number, source->text_page_count) : NULL;
    g_autoptr(PangoLayout) header = create_margin_layout (context, settings->header, settings->header_font, PANGO_ALIGN_LEFT);
    g_autoptr(PangoLayout) footer = create_margin_layout (context, settings->footer, settings->footer_font, PANGO_ALIGN_LEFT);
    g_autoptr(PangoLayout) number = create_margin_layout (
        context, page_number, settings->footer_font, settings->page_number_alignment);
    double number_y = gtk_print_context_get_height (context) - layout_height (number);

    cairo_set_source_rgb (cr, 0, 0, 0);
    draw_margin_layout (cr, header, 0);
    draw_margin_layout (cr, footer, number_y - layout_height (footer));
    draw_margin_layout (cr, number, number_y);

    cairo_save (cr);
    cairo_rectangle (cr, 0, source->text_top, gtk_print_context_get_width (context), source->text_height);
    cairo_clip (cr);
    for (int i = page->first; i < page->first + page->count; i++) {
        const TextLine *line = &g_array_index (source->text_lines, TextLine, i);
        cairo_move_to (cr, (double) line->x / PANGO_SCALE,
                           source->text_top + (double) (line->baseline - page->top) / PANGO_SCALE);
        pango_cairo_show_layout_line (cr, line->line);
    }
    cairo_restore (cr);
}

static void
draw_page (GtkPrintOperation *operation, GtkPrintContext *context, int number, gpointer data)
{
    (void) operation;
    PrintJob *job = data;
    const PrintPage *page = &g_array_index (job->pages, PrintPage, number);
    PrintSource *source = page->source;
    cairo_t *cr = gtk_print_context_get_cairo_context (context);

    cairo_save (cr);
    switch (source->kind) {
    case SOURCE_TEXT:
        draw_text (job, context, page);
        break;
    case SOURCE_PDF: {
        PopplerPage *pdf_page = poppler_document_get_page (source->pdf, page->first);
        double width, height;
        poppler_page_get_size (pdf_page, &width, &height);
        if (width > 0 && height > 0) {
            fit_page (context, width, height);
            poppler_page_render_for_printing (pdf_page, cr);
        }
        g_object_unref (pdf_page);
        break;
    }
    case SOURCE_IMAGE:
        draw_photos (job, context, page);
        break;
    }
    cairo_restore (cr);
}

static GtkWidget *
create_photo_options (const PrintJob *job)
{

    GtkWidget *options = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *label = gtk_label_new_with_mnemonic ("_Layout");
    GtkWidget *format = gtk_combo_box_text_new ();
    GtkWidget *fill = gtk_check_button_new_with_mnemonic ("_Fill each frame (crop to fit)");
    GtkWidget *quality_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *quality_label = gtk_label_new_with_mnemonic (_("_Quality"));
    GtkWidget *quality = gtk_combo_box_text_new ();

    gtk_container_set_border_width (GTK_CONTAINER (options), 12);
    gtk_label_set_mnemonic_widget (GTK_LABEL (label), format);

    for (unsigned i = 0; i < G_N_ELEMENTS (photo_layouts); i++) {
        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (format), photo_layouts[i].name);
    }
    gtk_combo_box_set_active (GTK_COMBO_BOX (format), job->photo_format);
    gtk_label_set_mnemonic_widget (GTK_LABEL (quality_label), quality);
    for (unsigned i = 0; i < G_N_ELEMENTS (photo_qualities); i++) {
        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (quality), _(photo_qualities[i].label));
        if (photo_qualities[i].quality == job->photo_quality) {
            gtk_combo_box_set_active (GTK_COMBO_BOX (quality), i);
        }
    }
    gtk_box_pack_start (GTK_BOX (quality_row), quality_label, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (quality_row), quality, FALSE, FALSE, 0);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (fill), job->fill_photo);
    gtk_box_pack_start (GTK_BOX (row), label, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (row), format, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (options), row, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (options), quality_row, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (options), fill, FALSE, FALSE, 0);
    g_object_set_data (G_OBJECT (options), "photo-format", format);
    g_object_set_data (G_OBJECT (options), "photo-quality", quality);
    g_object_set_data (G_OBJECT (options), "fill-photo", fill);
    gtk_widget_show_all (options);
    return options;
}

static void
apply_photo_options (GtkPrintOperation *operation, GtkWidget *options, PrintJob *job)
{
    GtkComboBox *format = g_object_get_data (G_OBJECT (options), "photo-format");
    GtkComboBox *quality = g_object_get_data (G_OBJECT (options), "photo-quality");
    GtkToggleButton *fill = g_object_get_data (G_OBJECT (options), "fill-photo");

    int active = gtk_combo_box_get_active (format);
    if (active >= 0 && (unsigned) active < G_N_ELEMENTS (photo_layouts)) {
        job->photo_format = active;
    }
    job->fill_photo = gtk_toggle_button_get_active (fill);

    active = gtk_combo_box_get_active (quality);
    if (active >= 0 && (unsigned) active < G_N_ELEMENTS (photo_qualities)) {
        job->photo_quality = photo_qualities[active].quality;
    }

    GtkPrintSettings *settings = gtk_print_operation_get_print_settings (operation);
    if (settings != NULL) {
        gtk_print_settings_set_quality (settings, job->photo_quality);
    }
}

static GtkWidget *
create_print_options (GtkPrintOperation *operation, gpointer data)
{
    (void) operation;
    PrintJob *job = data;
    GtkWidget *options = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *photo = job->has_images ? create_photo_options (job) : NULL;
    GtkWidget *text = job->has_text ? nemo_print_text_settings_widget (job->text_settings) : NULL;

    if (photo != NULL && text != NULL) {
        GtkWidget *notebook = gtk_notebook_new ();
        gtk_notebook_append_page (GTK_NOTEBOOK (notebook), text, gtk_label_new (_("Text")));
        gtk_notebook_append_page (GTK_NOTEBOOK (notebook), photo, gtk_label_new (_("Photos")));
        gtk_box_pack_start (GTK_BOX (options), notebook, TRUE, TRUE, 0);
    } else if (text != NULL || photo != NULL) {
        gtk_box_pack_start (GTK_BOX (options), text != NULL ? text : photo, TRUE, TRUE, 0);
    }

    if (job->sources->len > 1 && !job->has_images) {
        GtkWidget *separate = gtk_check_button_new_with_mnemonic (_("Print each _document as a separate job"));
        gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (separate), job->separate_documents);
        gtk_widget_set_margin_start (separate, 12);
        gtk_widget_set_margin_bottom (separate, 12);
        gtk_box_pack_start (GTK_BOX (options), separate, FALSE, FALSE, 0);
        g_object_set_data (G_OBJECT (options), "separate-documents", separate);
    }

    g_object_set_data (G_OBJECT (options), "photo-options", photo);
    g_object_set_data (G_OBJECT (options), "text-options", text);
    gtk_widget_show_all (options);
    return options;
}

static void
apply_print_options (GtkPrintOperation *operation, GtkWidget *options, gpointer data)
{
    PrintJob *job = data;
    GtkWidget *photo = g_object_get_data (G_OBJECT (options), "photo-options");
    GtkWidget *text = g_object_get_data (G_OBJECT (options), "text-options");

    if (photo != NULL) {
        apply_photo_options (operation, photo, job);
    }
    if (text != NULL) {
        nemo_print_text_settings_apply (job->text_settings, text);
    }
    GtkToggleButton *separate = g_object_get_data (G_OBJECT (options), "separate-documents");
    if (separate != NULL) {
        job->separate_documents = gtk_toggle_button_get_active (separate);
    }
}

typedef struct {
    PrintJob *job;
    GtkPageSetup *preview_setup;
    GtkPageSetup *separate_setup;
    GtkPrinter *printer;
} PrintDialogRun;

static void
record_selected_printer (GtkPrintOperation *operation, GtkWidget *options, gpointer data)
{
    (void) operation;
    PrintDialogRun *run = data;
    GtkWidget *window = gtk_widget_get_toplevel (options);

    if (GTK_IS_PRINT_UNIX_DIALOG (window)) {
        g_set_object (&run->printer, gtk_print_unix_dialog_get_selected_printer (GTK_PRINT_UNIX_DIALOG (window)));
    }
}

static void
begin_dialog_print (GtkPrintOperation *operation, GtkPrintContext *context, gpointer data)
{
    PrintDialogRun *run = data;
    begin_print (operation, context, run->job);

    /* A preview still shows the complete selection. Cancel the combined job
     * before it reaches the printer when the dialog requested separate jobs. */
    if (run->job->separate_documents && run->preview_setup == NULL) {
        run->separate_setup = gtk_page_setup_copy (gtk_print_context_get_page_setup (context));
        gtk_print_operation_cancel (operation);
    }
}

static gboolean
set_document_page_ranges (GtkPrintSettings *settings, int first, int count)
{
    if (gtk_print_settings_get_print_pages (settings) != GTK_PRINT_PAGES_RANGES) {
        return TRUE;
    }

    int length;
    int out = 0;
    g_autofree GtkPageRange *ranges = gtk_print_settings_get_page_ranges (settings, &length);
    for (int i = 0; i < length; i++) {
        int start = MAX (ranges[i].start, first);
        int end = ranges[i].end < 0 ? first + count - 1 : MIN (ranges[i].end, first + count - 1);

        if (start <= end) {
            ranges[out++] = (GtkPageRange) { start - first, end - first };
        }
    }
    if (out == 0) {
        return FALSE;
    }
    gtk_print_settings_set_page_ranges (settings, ranges, out);
    return TRUE;
}

typedef struct {
    PrintJob *job;
    GtkPageRange *ranges;
    int count;
} DocumentExport;

static void
begin_document_export (GtkPrintOperation *operation, GtkPrintContext *context, gpointer data)
{
    DocumentExport *export = data;
    begin_print (operation, context, export->job);

    if (export->count == 0) {
        return;
    }

    GArray *pages = export->job->pages;
    unsigned keep = 0;
    for (unsigned i = 0; i < pages->len; i++) {
        for (int r = 0; r < export->count; r++) {
            if ((int) i >= export->ranges[r].start && (int) i <= export->ranges[r].end) {
                g_array_index (pages, PrintPage, keep++) = g_array_index (pages, PrintPage, i);
                break;
            }
        }
    }
    g_array_set_size (pages, keep);
    if (keep == 0) {
        gtk_print_operation_cancel (operation);
    } else {
        gtk_print_operation_set_n_pages (operation, keep);
    }
}

static GFile *
reserve_numbered_output (GFile *output, unsigned *next_number, GError **error)
{
    g_autoptr(GFile) directory = g_file_get_parent (output);
    g_autofree char *basename = g_file_get_basename (output);
    if (directory == NULL || basename == NULL) {
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, _("Choose a PDF filename."));
        return NULL;
    }
    const char *suffix = strrchr (basename, '.');

    if (suffix == basename || suffix == NULL) {
        suffix = basename + strlen (basename);
    }
    g_autofree char *stem = g_strndup (basename, suffix - basename);

    for (; *next_number > 0; (*next_number)++) {
        g_autofree char *name = g_strdup_printf ("%s (%u)%s", stem, *next_number, suffix);
        g_autoptr(GFile) file = g_file_get_child (directory, name);
        g_autoptr(GError) create_error = NULL;
        g_autoptr(GFileOutputStream) stream = g_file_create (file, G_FILE_CREATE_NONE, NULL, &create_error);

        if (stream == NULL) {
            if (g_error_matches (create_error, G_IO_ERROR, G_IO_ERROR_EXISTS)) {
                continue;
            }
            g_propagate_error (error, g_steal_pointer (&create_error));
            return NULL;
        }
        if (!g_output_stream_close (G_OUTPUT_STREAM (stream), NULL, error)) {
            g_file_delete (file, NULL, NULL);
            return NULL;
        }
        (*next_number)++;
        return g_steal_pointer (&file);
    }

    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_EXISTS, _("No available numbered output name."));
    return NULL;
}

static GtkPrintOperation *
new_print_operation (const char *title, GtkPrintSettings *settings, GtkPageSetup *setup)
{
    GtkPrintOperation *operation = gtk_print_operation_new ();
    gtk_print_operation_set_unit (operation, GTK_UNIT_POINTS);
    gtk_print_operation_set_embed_page_setup (operation, TRUE);
    gtk_print_operation_set_show_progress (operation, TRUE);
    gtk_print_operation_set_job_name (operation, title != NULL ? title : _("Nemo print"));

    if (settings != NULL) {
        gtk_print_operation_set_print_settings (operation, settings);
    }
    if (setup != NULL) {
        gtk_print_operation_set_default_page_setup (operation, setup);
    }
    return operation;
}

static GFile *
create_document_stage (GFile *destination, GError **error)
{
    if (destination == NULL) {
        GFileIOStream *stream = NULL;
        GFile *file = g_file_new_tmp ("nemo-print-XXXXXX", &stream, error);
        if (stream != NULL) {
            g_object_unref (stream);
        }
        return file;
    }

    g_autofree char *path = g_file_get_path (destination);
    g_autofree char *directory = g_path_get_dirname (path);
    g_autofree char *temporary = g_build_filename (directory, ".nemo-print-XXXXXX", NULL);
    int fd = g_mkstemp (temporary);
    if (fd < 0) {
        int code = errno;
        g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s", g_strerror (code));
        return NULL;
    }
    if (!g_close (fd, error)) {
        g_unlink (temporary);
        return NULL;
    }
    return g_file_new_for_path (temporary);
}

typedef struct {
    GMainLoop *loop;
    gboolean sent;
    GError *error;
} PrintSubmission;

static void
document_submitted (GtkPrintJob *job, gpointer data, const GError *error)
{
    (void) job;
    PrintSubmission *submission = data;
    submission->sent = TRUE;
    if (error != NULL) {
        submission->error = g_error_copy (error);
    }
    g_main_loop_quit (submission->loop);
}

static gboolean
send_document (const char *title, GtkPrinter *printer, GtkPrintSettings *settings,
               GtkPageSetup *setup, const char *path, GError **error)
{
    GtkPrintJob *job = gtk_print_job_new (title != NULL ? title : _("Nemo print"), printer, settings, setup);
    if (!gtk_print_job_set_source_file (job, path, error)) {
        g_object_unref (job);
        return FALSE;
    }

    g_autoptr(GMainLoop) loop = g_main_loop_new (NULL, FALSE);
    PrintSubmission submission = { .loop = loop };
    gtk_print_job_send (job, document_submitted, &submission, NULL);
    if (!submission.sent) {
        g_main_loop_run (loop);
    }
    g_object_unref (job);
    if (submission.error != NULL) {
        g_propagate_error (error, submission.error);
        return FALSE;
    }
    return TRUE;
}

static GtkPrintOperationResult
print_documents_separately (const PrintJob *selection, GtkPrintSettings *settings,
                            GtkPageSetup *setup, GtkPrinter *printer, GError **error)
{
    const char *uri = gtk_print_settings_get (settings, GTK_PRINT_SETTINGS_OUTPUT_URI);
    g_autoptr(GFile) output = uri != NULL && *uri != '\0' ? g_file_new_for_uri (uri) : NULL;
    if (output != NULL) {
        const char *format = gtk_print_settings_get (settings, GTK_PRINT_SETTINGS_OUTPUT_FILE_FORMAT);
        if (!g_file_is_native (output) || (format != NULL && strcmp (format, "pdf") != 0)) {
            g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                                 _("Separate file output requires a local PDF destination."));
            return GTK_PRINT_OPERATION_RESULT_ERROR;
        }
    } else if (printer == NULL || !gtk_printer_accepts_pdf (printer)) {
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                             _("Separate print jobs require a printer that accepts PDF."));
        return GTK_PRINT_OPERATION_RESULT_ERROR;
    }

    g_autoptr(GPtrArray) sources = g_ptr_array_new ();
    g_autoptr(GArray) pages = g_array_new (FALSE, FALSE, sizeof (PrintPage));
    PrintJob job = *selection;
    job.sources = sources;
    job.pages = pages;
    unsigned next_number = 1;
    unsigned first = 0;

    for (guint i = 0; i < selection->sources->len; i++) {
        PrintSource *source = g_ptr_array_index (selection->sources, i);
        unsigned end = first;
        while (end < selection->pages->len &&
               g_array_index (selection->pages, PrintPage, end).source == source) {
            end++;
        }

        g_autoptr(GtkPrintSettings) document_settings = gtk_print_settings_copy (settings);
        gboolean included = set_document_page_ranges (document_settings, first, end - first);
        first = end;
        if (!included) {
            continue;
        }

        g_autoptr(GFile) reserved = NULL;
        if (output != NULL) {
            if (next_number == 1) {
                /* GTK has already asked about replacing the chosen first file. */
                next_number = 2;
            } else {
                reserved = reserve_numbered_output (output, &next_number, error);
                if (reserved == NULL) {
                    return GTK_PRINT_OPERATION_RESULT_ERROR;
                }
            }
        }

        GFile *destination = reserved != NULL ? reserved : output;
        g_autoptr(GFile) stage = create_document_stage (destination, error);
        if (stage == NULL) {
            if (reserved != NULL) {
                g_file_delete (reserved, NULL, NULL);
            }
            return GTK_PRINT_OPERATION_RESULT_ERROR;
        }

        g_ptr_array_set_size (sources, 0);
        g_ptr_array_add (sources, source);
        g_autofree GtkPageRange *ranges = NULL;
        DocumentExport export = { .job = &job };
        if (gtk_print_settings_get_print_pages (document_settings) == GTK_PRINT_PAGES_RANGES) {
            ranges = gtk_print_settings_get_page_ranges (document_settings, &export.count);
            export.ranges = ranges;
            gtk_print_settings_set_print_pages (document_settings, GTK_PRINT_PAGES_ALL);
        }

        g_autoptr(GtkPrintOperation) operation = new_print_operation (source->title, document_settings, setup);
        g_autofree char *path = g_file_get_path (stage);
        gtk_print_operation_set_export_filename (operation, path);
        g_signal_connect (operation, "begin-print", G_CALLBACK (begin_document_export), &export);
        g_signal_connect (operation, "draw-page", G_CALLBACK (draw_page), &job);
        GtkPrintOperationResult result = gtk_print_operation_run (
            operation, GTK_PRINT_OPERATION_ACTION_EXPORT, NULL, error);

        if (result == GTK_PRINT_OPERATION_RESULT_APPLY) {
            gboolean delivered = destination != NULL ?
                g_file_move (stage, destination, G_FILE_COPY_OVERWRITE | G_FILE_COPY_NO_FALLBACK_FOR_MOVE,
                             NULL, NULL, NULL, error) :
                send_document (source->title, printer, document_settings, setup, path, error);
            if (!delivered) {
                result = GTK_PRINT_OPERATION_RESULT_ERROR;
            }
        }
        g_file_delete (stage, NULL, NULL);

        if (result != GTK_PRINT_OPERATION_RESULT_APPLY) {
            if (reserved != NULL) {
                g_file_delete (reserved, NULL, NULL);
            }
            if (result == GTK_PRINT_OPERATION_RESULT_ERROR && error != NULL && *error != NULL && source->title != NULL) {
                g_prefix_error (error, "%s: ", source->title);
            }
            return result;
        }
    }
    return GTK_PRINT_OPERATION_RESULT_APPLY;
}

static void
show_error (const char *message, const char *detail)
{
    GtkWidget *dialog = gtk_message_dialog_new (NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR,
                                               GTK_BUTTONS_CLOSE, "%s", message);
    gtk_message_dialog_format_secondary_text (GTK_MESSAGE_DIALOG (dialog), "%s", detail);
    gtk_dialog_run (GTK_DIALOG (dialog));
    gtk_widget_destroy (dialog);
}

int
main (int argc, char **argv)
{
    g_autoptr(GError) error = NULL;
    setlocale (LC_ALL, "");
    bindtextdomain ("nemo-print", "/usr/share/locale");
    bind_textdomain_codeset ("nemo-print", "UTF-8");
    textdomain ("nemo-print");
    if (!gtk_init_with_args (&argc, &argv, "FILE…", NULL, NULL, &error)) {
        g_printerr ("nemo-print: %s\n", error->message);
        return EXIT_FAILURE;
    }
    if (argc < 2) {
        return EXIT_SUCCESS;
    }

    g_autoptr(GPtrArray) sources = g_ptr_array_new_with_free_func (print_source_free);
    gboolean has_images = FALSE;
    gboolean has_text = FALSE;
    for (int i = 1; i < argc; i++) {
        g_autoptr(GFile) file = g_file_new_for_commandline_arg (argv[i]);
        PrintSource *source = load_source (file, &error);
        if (source == NULL) {
            g_autofree char *name = g_file_get_parse_name (file);
            g_autofree char *message = g_strdup_printf ("Could not open %s for printing.", name);
            show_error (message, error->message);
            return EXIT_FAILURE;
        }
        g_autofree char *basename = g_file_get_basename (file);
        source->title = basename != NULL ? g_filename_display_name (basename) : NULL;
        g_ptr_array_add (sources, source);
        has_images |= source->kind == SOURCE_IMAGE;
        has_text |= source->kind == SOURCE_TEXT;
    }

    g_autoptr(GArray) pages = g_array_new (FALSE, FALSE, sizeof (PrintPage));
    g_auto(NemoPrintTextSettings) text_settings = { .page_number_alignment = PANGO_ALIGN_RIGHT };
    PrintJob job = {
        .sources = sources,
        .pages = pages,
        .photo_quality = GTK_PRINT_QUALITY_NORMAL,
        .has_images = has_images,
        .has_text = has_text,
        .separate_documents = sources->len > 1 && !has_images,
        .text_settings = &text_settings,
    };
    g_autoptr(GtkPrintSettings) settings = NULL;
    g_autoptr(GtkPageSetup) page_setup = NULL;
    PrintSource *first_file = g_ptr_array_index (sources, 0);
    const char *title = argc == 2 ? first_file->title : NULL;
    gboolean has_options = has_text || has_images || sources->len > 1;

    for (;;) {
        PrintDialogRun run = { .job = &job };
        g_autoptr(GtkPrintOperation) operation = new_print_operation (title, settings, page_setup);

        if (has_options) {
            gtk_print_operation_set_custom_tab_label (
                operation, has_text || !has_images ? _("Print settings") : _("Photos"));
            g_signal_connect (operation, "create-custom-widget", G_CALLBACK (create_print_options), &job);
            g_signal_connect (operation, "custom-widget-apply", G_CALLBACK (apply_print_options), &job);
            g_signal_connect (operation, "custom-widget-apply", G_CALLBACK (record_selected_printer), &run);
        }

        nemo_print_connect_preview (operation, &run.preview_setup);
        g_signal_connect (operation, "begin-print", G_CALLBACK (begin_dialog_print), &run);
        g_signal_connect (operation, "draw-page", G_CALLBACK (draw_page), &job);
        GtkPrintOperationResult result = gtk_print_operation_run (
            operation, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, NULL, &error);
        g_autoptr(GtkPageSetup) preview_setup = run.preview_setup;
        g_autoptr(GtkPageSetup) separate_setup = run.separate_setup;
        if (result == GTK_PRINT_OPERATION_RESULT_CANCEL && separate_setup != NULL) {
            result = print_documents_separately (&job, gtk_print_operation_get_print_settings (operation),
                                                 separate_setup, run.printer, &error);
        }
        g_clear_object (&run.printer);
        if (result == GTK_PRINT_OPERATION_RESULT_ERROR) {
            show_error (_("Printing failed."), error != NULL ? error->message : _("Unknown printing error."));
            return EXIT_FAILURE;
        }
        if (preview_setup == NULL) {
            return EXIT_SUCCESS;
        }
        g_set_object (&settings, gtk_print_operation_get_print_settings (operation));
        g_set_object (&page_setup, preview_setup);
    }
}
