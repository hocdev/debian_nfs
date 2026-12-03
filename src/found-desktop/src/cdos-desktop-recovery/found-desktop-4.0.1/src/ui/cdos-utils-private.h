#ifndef __CDOS_UTILS_PRIVATE_H__
#define __CDOS_UTILS_PRIVATE_H__

#include <glib.h>

void cdos_utils_to_lower_case (gchar *str);

gchar **cdos_strv_elem_del_by_nth (gchar **strv, gint n);

gchar **cdos_strv_elem_del_by_str (gchar **strv, const gchar *str);

gchar **cdos_strv_elem_add (const gchar **strv, const gchar *str);

gchar **cdos_strv_elem_insert (const gchar **strv, const gchar *str, gint index);

#endif /* __CDOS_UTILS_PRIVATE_H__ */
