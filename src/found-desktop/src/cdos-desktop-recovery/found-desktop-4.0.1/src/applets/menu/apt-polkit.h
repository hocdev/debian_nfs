#ifndef __APT_POLKIT_H__
#define __APT_POLKIT_H__

#include <glib.h>

gint apt_polkit_remove_package (const char *desktop_file);
void apt_polkit_remove_app (GAppInfo *app_info);

#endif
