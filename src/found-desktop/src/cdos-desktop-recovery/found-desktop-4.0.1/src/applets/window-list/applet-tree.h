#ifndef __APPLET_TREE_H__
#define __APPLET_TREE_H__

#include <glib.h>

gint applet_tree_key_compare (gconstpointer a, gconstpointer b, gpointer user_data);

gpointer applet_tree_get_first_node (GTree *tree);

#endif // __APPLET_TREE_H__
