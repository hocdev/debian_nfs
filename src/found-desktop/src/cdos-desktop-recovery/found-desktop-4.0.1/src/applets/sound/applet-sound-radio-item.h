/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "cdos-popup-base-menu-item.h"

#define APPLET_TYPE_SOUND_RADIO_ITEM (applet_sound_radio_item_get_type ())
G_DECLARE_FINAL_TYPE (AppletSoundRadioItem, applet_sound_radio_item, APPLET, SOUND_RADIO_ITEM, CdosPopupBaseMenuItem)

AppletSoundRadioItem *applet_sound_radio_item_new (const gchar *label, const gchar *icon_name, guint id);
AppletSoundRadioItem *find_item_from_id (ClutterActor *container, guint id);

G_GNUC_INTERNAL void applet_sound_radio_item_set_selected (AppletSoundRadioItem *item, gboolean selected);
