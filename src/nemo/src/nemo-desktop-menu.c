/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#define GDK_DISABLE_DEPRECATION_WARNINGS
#include <dlfcn.h>
#include <gtk/gtk.h>

static void
reorder_desktop_background_menu(GtkMenu *menu)
{
    GtkWidget *arrange = NULL;
    GtkWidget *refresh = NULL;
    GtkAction *refresh_action = NULL;
    GtkWidget *paste = NULL;
    GtkWidget *background = NULL;
    GtkWidget *resolution = NULL;
    gint view_position = -1;
    gint position = 0;

    GList *children = gtk_container_get_children(GTK_CONTAINER(menu));
    for (GList *node = children; node != NULL; node = node->next, position++) {
        GtkWidget *item = node->data;
        if (!GTK_IS_ACTIVATABLE(item))
            continue;

        GtkAction *action = gtk_activatable_get_related_action(GTK_ACTIVATABLE(item));
        if (action == NULL)
            continue;

        const gchar *name = gtk_action_get_name(action);
        if (g_str_equal(name, "View"))
            view_position = position;
        else if (g_str_equal(name, "Desktop Arrange Items"))
            arrange = item;
        else if (g_str_equal(name, "Refresh")) {
            refresh = item;
            refresh_action = action;
        } else if (g_str_equal(name, "Paste"))
            paste = item;
        else if (g_str_has_suffix(name, "\\schange-background.nemo_action"))
            background = item;
        else if (g_str_has_suffix(name, "\\sscreen-resolution.nemo_action"))
            resolution = item;
    }
    g_list_free(children);

    if (view_position < 0 || refresh == NULL || paste == NULL)
        return;

    if (refresh_action != NULL &&
        g_strcmp0(gtk_action_get_label(refresh_action), "_Refresh") != 0)
        gtk_action_set_label(refresh_action, "_Refresh");

    /* Leave the GtkUIManager paths intact for Nemo's action updates. */
    position = view_position + 1;
    if (arrange != NULL)
        gtk_menu_reorder_child(menu, arrange, position++);
    gtk_menu_reorder_child(menu, refresh, position++);
    gtk_menu_reorder_child(menu, paste, position);
    if (background != NULL)
        gtk_menu_reorder_child(menu, background, -1);
    if (resolution != NULL)
        gtk_menu_reorder_child(menu, resolution, -1);

    /* Moving the actions can leave two separators around an empty group. */
    gboolean after_separator = FALSE;
    children = gtk_container_get_children(GTK_CONTAINER(menu));
    for (GList *node = children; node != NULL; node = node->next) {
        GtkWidget *item = node->data;
        if (!gtk_widget_get_visible(item))
            continue;

        gboolean is_separator = GTK_IS_SEPARATOR_MENU_ITEM(item);
        if (is_separator && after_separator)
            gtk_widget_hide(item);
        after_separator = is_separator;
    }
    g_list_free(children);
}

void
gtk_menu_popup(GtkMenu *menu, GtkWidget *parent_menu_shell,
               GtkWidget *parent_menu_item, GtkMenuPositionFunc func,
               gpointer data, guint button, guint32 activate_time)
{
    static gpointer original;

    if (g_once_init_enter(&original)) {
        gpointer function = dlsym(RTLD_NEXT, "gtk_menu_popup");
        g_assert(function != NULL);
        g_once_init_leave(&original, function);
    }

    if (parent_menu_shell == NULL && parent_menu_item == NULL)
        reorder_desktop_background_menu(menu);

    void (*popup)(GtkMenu *, GtkWidget *, GtkWidget *, GtkMenuPositionFunc,
                  gpointer, guint, guint32) = original;
    popup(menu, parent_menu_shell, parent_menu_item, func, data, button, activate_time);
}

void
gtk_menu_popup_at_pointer(GtkMenu *menu, const GdkEvent *trigger_event)
{
    static gpointer original;

    if (g_once_init_enter(&original)) {
        gpointer function = dlsym(RTLD_NEXT, "gtk_menu_popup_at_pointer");
        g_assert(function != NULL);
        g_once_init_leave(&original, function);
    }

    reorder_desktop_background_menu(menu);

    void (*popup)(GtkMenu *, const GdkEvent *) = original;
    popup(menu, trigger_event);
}
