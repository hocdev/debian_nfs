#ifndef __CDOS_POPUP_SEPARATOR_MENU_ITEM_H__
#define __CDOS_POPUP_SEPARATOR_MENU_ITEM_H__

#include "cdos-popup-base-menu-item.h"

#define CDOS_TYPE_POPUP_SEPARATOR_MENU_ITEM  (cdos_popup_separator_menu_item_get_type())
G_DECLARE_FINAL_TYPE (CdosPopupSeparatorMenuItem, cdos_popup_separator_menu_item,
                      CDOS, POPUP_SEPARATOR_MENU_ITEM, CdosPopupBaseMenuItem)

CdosPopupSeparatorMenuItem *cdos_popup_separator_menu_item_new (void);

StWidget *cdos_popup_separator_menu_item_get_separator (CdosPopupSeparatorMenuItem *self);

#endif /*__CDOS_POPUP_SEPARATOR_MENU_ITEM_H__*/
