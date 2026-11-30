/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <gtk/gtk.h>
#include <locale.h>
#include <pango/pangocairo.h>
#include <poppler.h>
#include <stdlib.h>
#include <string.h>

#include "print-preview.h"

typedef enum {
    SOURCE_TEXT,
    SOURCE_PDF,
    SOURCE_IMAGE,
} SourceKind;

typedef struct {
    SourceKind kind;
    union {
        char *text;
        PopplerDocument *pdf;
        GdkPixbuf *image;
    };
    PangoLayout *layout;
    GArray *text_lines;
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
    gboolean fill_photo;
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
paginate_text (PrintSource *source, GtkPrintContext *context, GArray *pages)
{
    int available_height = gtk_print_context_get_height (context) * PANGO_SCALE;
    PangoFontDescription *font = pango_font_description_from_string ("Sans 12");

    g_clear_pointer (&source->text_lines, g_array_unref);
    g_clear_object (&source->layout);
    source->layout = gtk_print_context_create_pango_layout (context);
    source->text_lines = g_array_new (FALSE, FALSE, sizeof (TextLine));
    pango_layout_set_font_description (source->layout, font);
    pango_font_description_free (font);
    pango_layout_set_text (source->layout, source->text, -1);
    pango_layout_set_width (source->layout, gtk_print_context_get_width (context) * PANGO_SCALE);
    pango_layout_set_wrap (source->layout, PANGO_WRAP_WORD_CHAR);

    PangoLayoutIter *iterator = pango_layout_get_iter (source->layout);
    PrintPage page = { .source = source };

    do {
        int top, bottom;
        PangoRectangle logical;
        pango_layout_iter_get_line_yrange (iterator, &top, &bottom);
        pango_layout_iter_get_line_extents (iterator, NULL, &logical);

        if (page.count != 0 && bottom - page.top > available_height) {
            g_array_append_val (pages, page);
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
    g_array_append_val (pages, page);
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
            paginate_text (source, context, job->pages);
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
        cairo_set_source_rgb (cr, 0, 0, 0);
        for (int i = page->first; i < page->first + page->count; i++) {
            const TextLine *line = &g_array_index (source->text_lines, TextLine, i);
            cairo_move_to (cr, (double) line->x / PANGO_SCALE,
                               (double) (line->baseline - page->top) / PANGO_SCALE);
            pango_cairo_show_layout_line (cr, line->line);
        }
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
create_photo_options (GtkPrintOperation *operation, gpointer data)
{
    (void) operation;
    PrintJob *job = data;

    GtkWidget *options = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *label = gtk_label_new_with_mnemonic ("_Layout");
    GtkWidget *format = gtk_combo_box_text_new ();
    GtkWidget *fill = gtk_check_button_new_with_mnemonic ("_Fill each frame (crop to fit)");

    gtk_container_set_border_width (GTK_CONTAINER (options), 12);
    gtk_label_set_mnemonic_widget (GTK_LABEL (label), format);

    for (unsigned i = 0; i < G_N_ELEMENTS (photo_layouts); i++) {
        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (format), photo_layouts[i].name);
    }
    gtk_combo_box_set_active (GTK_COMBO_BOX (format), job->photo_format);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (fill), job->fill_photo);
    gtk_box_pack_start (GTK_BOX (row), label, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (row), format, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (options), row, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (options), fill, FALSE, FALSE, 0);
    g_object_set_data (G_OBJECT (options), "photo-format", format);
    g_object_set_data (G_OBJECT (options), "fill-photo", fill);
    gtk_widget_show_all (options);
    return options;
}

static void
apply_photo_options (GtkPrintOperation *operation, GtkWidget *options, gpointer data)
{
    (void) operation;
    PrintJob *job = data;
    GtkComboBox *format = g_object_get_data (G_OBJECT (options), "photo-format");
    GtkToggleButton *fill = g_object_get_data (G_OBJECT (options), "fill-photo");

    int active = gtk_combo_box_get_active (format);
    if (active >= 0 && (unsigned) active < G_N_ELEMENTS (photo_layouts)) {
        job->photo_format = active;
    }
    job->fill_photo = gtk_toggle_button_get_active (fill);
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
    if (!gtk_init_with_args (&argc, &argv, "FILE…", NULL, NULL, &error)) {
        g_printerr ("nemo-print: %s\n", error->message);
        return EXIT_FAILURE;
    }
    if (argc < 2) {
        return EXIT_SUCCESS;
    }

    g_autoptr(GPtrArray) sources = g_ptr_array_new_with_free_func (print_source_free);
    gboolean has_images = FALSE;
    for (int i = 1; i < argc; i++) {
        g_autoptr(GFile) file = g_file_new_for_commandline_arg (argv[i]);
        PrintSource *source = load_source (file, &error);
        if (source == NULL) {
            g_autofree char *name = g_file_get_parse_name (file);
            g_autofree char *message = g_strdup_printf ("Could not open %s for printing.", name);
            show_error (message, error->message);
            return EXIT_FAILURE;
        }
        g_ptr_array_add (sources, source);
        has_images |= source->kind == SOURCE_IMAGE;
    }

    g_autoptr(GArray) pages = g_array_new (FALSE, FALSE, sizeof (PrintPage));
    PrintJob job = { .sources = sources, .pages = pages };
    g_autoptr(GtkPrintSettings) settings = NULL;
    g_autoptr(GtkPageSetup) page_setup = NULL;
    g_autoptr(GFile) first_file = g_file_new_for_commandline_arg (argv[1]);
    g_autofree char *basename = g_file_get_basename (first_file);
    g_autofree char *title = basename != NULL ? g_filename_display_name (basename) : NULL;

    for (;;) {
        g_autoptr(GtkPageSetup) preview_setup = NULL;
        g_autoptr(GtkPrintOperation) operation = gtk_print_operation_new ();
        gtk_print_operation_set_unit (operation, GTK_UNIT_POINTS);
        gtk_print_operation_set_embed_page_setup (operation, TRUE);
        gtk_print_operation_set_show_progress (operation, TRUE);
        gtk_print_operation_set_job_name (operation, argc == 2 && title != NULL ? title : "Nemo print");

        if (settings != NULL) {
            gtk_print_operation_set_print_settings (operation, settings);
        }
        if (page_setup != NULL) {
            gtk_print_operation_set_default_page_setup (operation, page_setup);
        }
        if (has_images) {
            gtk_print_operation_set_custom_tab_label (operation, "Photos");
            g_signal_connect (operation, "create-custom-widget", G_CALLBACK (create_photo_options), &job);
            g_signal_connect (operation, "custom-widget-apply", G_CALLBACK (apply_photo_options), &job);
        }

        nemo_print_connect_preview (operation, &preview_setup);
        g_signal_connect (operation, "begin-print", G_CALLBACK (begin_print), &job);
        g_signal_connect (operation, "draw-page", G_CALLBACK (draw_page), &job);
        GtkPrintOperationResult result = gtk_print_operation_run (
            operation, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, NULL, &error);
        if (result == GTK_PRINT_OPERATION_RESULT_ERROR) {
            show_error ("Printing failed.", error->message);
            return EXIT_FAILURE;
        }
        if (preview_setup == NULL) {
            return EXIT_SUCCESS;
        }
        g_set_object (&settings, gtk_print_operation_get_print_settings (operation));
        g_set_object (&page_setup, preview_setup);
    }
}
