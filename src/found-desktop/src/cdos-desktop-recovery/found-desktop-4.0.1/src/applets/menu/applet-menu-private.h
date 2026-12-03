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
// Created by zhangtao on 18-1-18.
// Email: zhangtao@cpu-os.ac.cn
//
#ifndef __APPLET_MENU_PRIVATE_H__
#define __APPLET_MENU_PRIVATE_H__

#define CDOS_SCHEMA                             "org.cdos"
#define CDOS_MENU_SCHEMA                        "org.cdos.menu"
#define MENU_VIEW_MODE                          "view-mode"
#define MENU_APPLICATIONS_CATEGORY_TYPE         "applications-category-type"
#define MENU_FAVORITES_CATEGORY_DRAGGABLE       "favorites-category-draggable"
#define CDOS_PANEL_LAUNCHERS                    "panel-launchers"
#define CDOS_PANEL_MAX_LAUNCHERS                "panel-launchers-max-number"

#define DEFAULT_ICON_SIZE 16
#define APP_ICON_SIZE_DEFAULT 24
#define APP_ICON_SIZE_BIG 32
#define MENU_ICON_SIZE_FACE 24

#define CATEGORY_DEFAULT_COLUMN_NUM	 3

#define MENU_RIGHT_PANEL_WIDTH  420.0
#define MENU_RIGHT_PANEL_HEIGHT 680.0

#define FAVORITES_FILE_URI (g_strconcat("", g_get_home_dir(), "/.cdos/configs/favorites-apps.xml", NULL))
#define FAVORITES_SOURCE  "/usr/share/cdos-desktop/data/favorites-apps.xml"

#endif //__APPLET_MENU_PRIVATE_H__
