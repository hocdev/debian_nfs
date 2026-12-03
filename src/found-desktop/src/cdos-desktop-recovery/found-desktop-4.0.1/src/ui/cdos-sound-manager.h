#ifndef __CDOS_SOUND_MANAGER_H__
#define __CDOS_SOUND_MANAGER_H__

#include <glib-object.h>

typedef struct _CdosSoundManager CdosSoundManager;

struct _CdosSoundManager
{
    /*成员变量*/
    GSettings *settings;
    GSettings *desktop_settings;
};

void cdos_sound_manager_play (const gchar *sound);
CdosSoundManager *cdos_sound_manager_new (void);
void cdos_sound_manager_destroy (CdosSoundManager *self);

#endif
