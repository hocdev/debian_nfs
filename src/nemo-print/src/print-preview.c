/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "print-preview.h"

typedef struct {
    GtkPrintOperation *operation;
    GtkPrintOperationPreview *preview;
    GtkPrintContext *context;
    GtkWidget *drawing_area;
    GtkWidget *page_input;
    GtkWidget *page_count;
    GArray *pages;
} PrintPreview;

static gboolean
draw_preview (GtkWidget *widget, cairo_t *cr, PrintPreview *preview)
{
    if (preview->pages->len == 0) {
        return FALSE;
    }

    GtkPageSetup *setup = gtk_print_context_get_page_setup (preview->context);
    double width = gtk_page_setup_get_paper_width (setup, GTK_UNIT_POINTS);
    double height = gtk_page_setup_get_paper_height (setup, GTK_UNIT_POINTS);
    double viewport_width = gtk_widget_get_allocated_width (widget);
    double viewport_height = gtk_widget_get_allocated_height (widget);
    double scale = MIN ((viewport_width - 24) / width, (viewport_height - 24) / height);

    if (scale <= 0) {
        return FALSE;
    }

    cairo_save (cr);
    cairo_set_source_rgb (cr, 0.28, 0.28, 0.28);
    cairo_paint (cr);
    cairo_translate (cr, (viewport_width - scale * width) / 2,
                         (viewport_height - scale * height) / 2);
    cairo_scale (cr, scale, scale);
    cairo_rectangle (cr, 0, 0, width, height);
    cairo_clip (cr);
    cairo_set_source_rgb (cr, 1, 1, 1);
    cairo_paint (cr);

    int index = gtk_spin_button_get_value_as_int (GTK_SPIN_BUTTON (preview->page_input)) - 1;
    int page = g_array_index (preview->pages, int, index);
    cairo_t *pagination_context = cairo_reference (gtk_print_context_get_cairo_context (preview->context));

    gtk_print_context_set_cairo_context (preview->context, cr, 72, 72);
    gtk_print_operation_preview_render_page (preview->preview, page);
    gtk_print_context_set_cairo_context (preview->context, pagination_context, 72, 72);
    cairo_destroy (pagination_context);
    cairo_restore (cr);
    return TRUE;
}

static void
preview_ready (GtkPrintOperationPreview *operation_preview, GtkPrintContext *context, PrintPreview *preview)
{
    (void) context;
    int page_count;
    g_object_get (preview->operation, "n-pages", &page_count, NULL);

    for (int page = 0; page < page_count; page++) {
        if (gtk_print_operation_preview_is_selected (operation_preview, page)) {
            g_array_append_val (preview->pages, page);
        }
    }

    if (preview->pages->len != 0) {
        g_autofree char *count = g_strdup_printf ("of %u", preview->pages->len);
        gtk_label_set_text (GTK_LABEL (preview->page_count), count);
        gtk_spin_button_set_range (GTK_SPIN_BUTTON (preview->page_input), 1, preview->pages->len);
        gtk_widget_set_sensitive (preview->page_input, preview->pages->len > 1);
    } else {
        gtk_label_set_text (GTK_LABEL (preview->page_count), "No pages selected");
    }
    gtk_widget_queue_draw (preview->drawing_area);
}

static void
close_preview (GtkWidget *window, PrintPreview *preview)
{
    (void) window;
    g_signal_handlers_disconnect_by_data (preview->preview, preview);
    gtk_print_operation_preview_end_preview (preview->preview);
    g_array_unref (preview->pages);
    g_object_unref (preview->operation);
    g_free (preview);
}

static void
close_preview_dialog (GtkDialog *dialog, int response, gpointer data)
{
    (void) response;
    (void) data;
    gtk_widget_destroy (GTK_WIDGET (dialog));
}

static gboolean
open_preview (GtkPrintOperation *operation, GtkPrintOperationPreview *operation_preview,
              GtkPrintContext *context, GtkWindow *parent, gpointer data)
{
    GtkPageSetup **preview_setup = data;
    GtkPageSetup *setup = gtk_print_context_get_page_setup (context);
    g_clear_object (preview_setup);
    *preview_setup = setup == NULL ? gtk_page_setup_new () : gtk_page_setup_copy (setup);
    GtkWidget *dialog = gtk_dialog_new_with_buttons ("Print Preview", parent,
        GTK_DIALOG_DESTROY_WITH_PARENT, "_Close", GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_default_size (GTK_WINDOW (dialog), 620, 720);

    PrintPreview *preview = g_new0 (PrintPreview, 1);
    preview->operation = g_object_ref (operation);
    preview->preview = operation_preview;
    preview->context = context;
    preview->pages = g_array_new (FALSE, FALSE, sizeof (int));
    preview->drawing_area = gtk_drawing_area_new ();
    preview->page_input = gtk_spin_button_new_with_range (1, 1, 1);
    preview->page_count = gtk_label_new (NULL);

    GtkWidget *toolbar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *label = gtk_label_new_with_mnemonic ("_Page");
    gtk_label_set_mnemonic_widget (GTK_LABEL (label), preview->page_input);
    gtk_container_set_border_width (GTK_CONTAINER (toolbar), 8);
    gtk_box_pack_start (GTK_BOX (toolbar), label, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (toolbar), preview->page_input, FALSE, FALSE, 0);
    gtk_box_pack_start (GTK_BOX (toolbar), preview->page_count, FALSE, FALSE, 0);
    gtk_widget_set_sensitive (preview->page_input, FALSE);

    GtkBox *content = GTK_BOX (gtk_dialog_get_content_area (GTK_DIALOG (dialog)));
    gtk_box_pack_start (content, toolbar, FALSE, FALSE, 0);
    gtk_box_pack_start (content, preview->drawing_area, TRUE, TRUE, 0);

    cairo_surface_t *surface = cairo_recording_surface_create (CAIRO_CONTENT_COLOR_ALPHA, NULL);
    cairo_t *pagination_context = cairo_create (surface);
    gtk_print_context_set_cairo_context (context, pagination_context, 72, 72);
    cairo_destroy (pagination_context);
    cairo_surface_destroy (surface);

    g_signal_connect_swapped (preview->page_input, "value-changed",
                              G_CALLBACK (gtk_widget_queue_draw), preview->drawing_area);
    g_signal_connect (preview->drawing_area, "draw", G_CALLBACK (draw_preview), preview);
    g_signal_connect (operation_preview, "ready", G_CALLBACK (preview_ready), preview);
    g_signal_connect (dialog, "response", G_CALLBACK (close_preview_dialog), NULL);
    g_signal_connect (dialog, "destroy", G_CALLBACK (close_preview), preview);
    gtk_widget_show_all (dialog);
    return TRUE;
}

void
nemo_print_connect_preview (GtkPrintOperation *operation, GtkPageSetup **preview_setup)
{
    g_signal_connect (operation, "preview", G_CALLBACK (open_preview), preview_setup);
}
