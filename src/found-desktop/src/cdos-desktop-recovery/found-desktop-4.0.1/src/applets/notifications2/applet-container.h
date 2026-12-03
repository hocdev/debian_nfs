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
#ifndef __APPLET_CONTAINER_H__
#define __APPLET_CONTAINER_H__

#include "st.h"

G_BEGIN_DECLS

#define APPLET_TYPE_CONTAINER            (applet_container_get_type ())
#define APPLET_CONTAINER(obj)            (G_TYPE_CHECK_INAPPLETANCE_CAAPPLET ((obj),    APPLET_TYPE_CONTAINER, AppletContainer))
#define APPLET_IS_CONTAINER(obj)         (G_TYPE_CHECK_INAPPLETANCE_TYPE ((obj),        APPLET_TYPE_CONTAINER))
#define APPLET_CONTAINER_CLASS(klass)    (G_TYPE_CHECK_CLASS_CAAPPLET ((klass),         APPLET_TYPE_CONTAINER, AppletContainerClass))
#define APPLET_IS_CONTAINER_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE ((klass),             APPLET_TYPE_CONTAINER))
#define APPLET_CONTAINER_GET_CLASS(obj)  (G_TYPE_INAPPLETANCE_GET_CLASS ((obj),         APPLET_TYPE_CONTAINER, AppletContainerClass))

typedef struct _AppletContainer    AppletContainer;
typedef struct _AppletContainerClass   AppletContainerClass;
typedef struct _AppletContainerPrivate AppletContainerPrivate;

struct _AppletContainer {
  StWidget parent;
  AppletContainerPrivate *priv;
};

struct _AppletContainerClass {
  StWidgetClass parent_class;
};

GType   applet_container_get_type             (void) G_GNUC_CONST;

G_END_DECLS

#endif /* __APPLET_CONTAINER_H__ */
