/** 
 * Copyright (c) 2016-2018 CPU and Fundamental Software Research Center, CAS
 *  
 * This software is published by the license of CPU-OS License，you can use and 
 * distibuted this software under this License. See CPU-OS Liense for more detail.
 *
 * You should have receive a copy of CPU-OS License. If not, please contact us 
 * by email <support_os@cpu-os.ac.cn>  
 * 
 **/
//
// Created by zhangtao on 17-12-25.
// Email: zhangtao@cpu-os.ac.cn
//

#ifndef __APPLET_KEYBOARD_H__
#define __APPLET_KEYBOARD_H__

#include "cdos-keyboard.h"
#include "cdos-icon-applet.h"

#define APPLET_TYPE_KEYBOARD (applet_keyboard_get_type())
#define APPLET_KEYBOARD(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj),APPLET_TYPE_KEYBOARD,AppletKeyboard))
#define APPLET_IS_KEYBOARD(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj),APPLET_TYPE_KEYBOARD))
#define APPLET_KEYBOARD_CLASS(klass) (G_TYPE_CHECK_CLASS_CAST((klass),APPLET_TYPE_KEYBOARD,AppletKeyboardClass))
#define APPLET_IS_KEYBOARD_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE((obj),APPLET_TYPE_KEYBOARD))
#define APPLET_KEYBOARD_GET_CLASS(obj) (G_TYPE_INSTANCE_GET_CLASS((obj),CDOS_TYPE_KEYBOARD,AppletKeyboardClass))

typedef struct _AppletKeyboard AppletKeyboard;
typedef struct _AppletKeyboardPrivate AppletKeyboardPrivate;
typedef struct _AppletKeyboardClass AppletKeyboardClass;

struct _AppletKeyboard
{
    CdosIconApplet parent;
    AppletKeyboardPrivate *priv;
};
struct _AppletKeyboardClass
{
    CdosIconAppletClass parent_class;
};

GType	applet_keyboard_get_type (void);
CdosApplet * applet_keyboard_main (MetaData *metadata, StSide orientation, gfloat panel_height, gchar *instance_id);

#endif //__APPLET_KEYBOARD_H__
