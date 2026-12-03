/*
 * Created by zhangtao on 16-7-04.
 */

#ifndef __CDOS_KEY_H__
#define __CDOS_KEY_H__
#include "cdos-box-pointer.h"
#include "caribou.h"

#define CDOS_TYPE_KEY  (cdos_key_get_type ())

G_DECLARE_FINAL_TYPE (CdosKey, cdos_key, CDOS, KEY, StButton)

CdosKey *cdos_key_new (CaribouKeyModel *key);

StWidget *cdos_key_get_actor_extended_keyboard (CdosKey *self);

CdosBoxPointer*  cdos_key_get_subkeys_box (CdosKey *self);

gfloat cdos_key_get_key_width (CdosKey *self);

#endif //__CDOS_KEY_H__
