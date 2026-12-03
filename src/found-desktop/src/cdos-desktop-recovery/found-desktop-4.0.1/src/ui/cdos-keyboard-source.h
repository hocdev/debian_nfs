/*
 * Created by zhangtao on 16-7-5.
 */

#ifndef __CDOS_KEYBOARD_SOURCE_H__
#define __CDOS_KEYBOARD_SOURCE_H__

#include "cdos-source.h"
#define CDOS_TYPE_KEYBOARD_SOURCE (cdos_keyboard_source_get_type())

#define CDOS_KEYBOARD_SOURCE(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj),CDOS_TYPE_KEYBOARD_SOURCE,CdosKeyboardSource))

#define CDOS_IS_KEYBOARD_SOURCE(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj),CDOS_TYPE_KEYBOARD_SOURCE))

#define CDOS_KEYBOARD_SOURCE_CLASS(klass) (G_TYPE_CHECK_CLASS_CAST((klass),CDOS_TYPE_KEYBOARD_SOURCE,CdosKeyboardSourceClass))

#define CDOS_IS_KEYBOARD_SOURCE_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE((obj),CDOS_TYPE_KEYBOARD_SOURCE))

#define CDOS_KEYBOARD_SOURCE_GET_CLASS(obj) (G_TYPE_INSTANCE_GET_CLASS((obj),CDOS_TYPE_KEYBOARD_SOURCE,CdosKeyboardSourceClass))

typedef struct _CdosKeyboardSource CdosKeyboardSource;
typedef struct _CdosKeyboardSourcePrivate CdosKeyboardSourcePrivate;

typedef struct _CdosKeyboardSourceClass CdosKeyboardSourceClass;

struct _CdosKeyboardSource
{
    CdosSource parent;
    CdosKeyboardSourcePrivate *priv;
};
struct _CdosKeyboardSourceClass
{
    CdosSourceClass parent_class;
};

GType	cdos_keyboard_source_get_type(void);

CdosKeyboardSource*  cdos_keyboard_source_new(CdosKeyboard *keyboard);

StWidget* cdos_keyboard_source_create_notification_icon(CdosKeyboardSource *self);

gboolean cdos_keyboard_source_handle_summary_click(CdosKeyboardSource *self);

void cdos_keyboard_source_open(CdosKeyboardSource *self);


#endif //__CDOS_KEYBOARD_SOURCE_H__
