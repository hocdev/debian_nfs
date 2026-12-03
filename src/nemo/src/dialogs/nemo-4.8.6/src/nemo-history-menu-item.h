#ifndef __NEMO_HISTORY_MENU_ITEM_H__
#define __NEMO_HISTORY_MENU_ITEM_H__

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define NEMO_TYPE_HISTORY_MENU_ITEM (nemo_history_menu_item_get_type ())

G_DECLARE_FINAL_TYPE (NemoHistoryMenuItem, nemo_history_menu_item, NEMO, HISTORY_MENU_ITEM, GtkMenuItem)

GtkWidget *nemo_history_menu_item_new (const gchar *history, 
                                       gboolean clear_all);
void nemo_history_menu_item_set_text (NemoHistoryMenuItem *item, 
                                      const gchar *text);
const gchar *nemo_history_menu_item_get_text (NemoHistoryMenuItem *item);
gboolean nemo_history_menu_item_is_clear_all (NemoHistoryMenuItem *item);

G_END_DECLS

#endif /* NEMO_HISTORY_MENU_ITEM_H */