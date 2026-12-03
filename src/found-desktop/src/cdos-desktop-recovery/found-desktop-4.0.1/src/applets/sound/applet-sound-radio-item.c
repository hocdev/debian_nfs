/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "applet-sound-radio-item.h"

struct _AppletSoundRadioItem
{
    CdosPopupBaseMenuItem parent;
    StBin *radio;
    ClutterActor *indicator;
    StWidget *icon_box;
    StWidget *icon;
    StWidget *label;
    guint id;
};

G_DEFINE_TYPE (AppletSoundRadioItem, applet_sound_radio_item, CDOS_TYPE_POPUP_BASE_MENU_ITEM)

static void
applet_sound_radio_item_class_init (AppletSoundRadioItemClass *klass)
{
}

static void
applet_sound_radio_item_init (AppletSoundRadioItem *self)
{
}

AppletSoundRadioItem *
applet_sound_radio_item_new (const gchar *label, const gchar *icon_name, guint id)
{
    AppletSoundRadioItem *self = g_object_new (APPLET_TYPE_SOUND_RADIO_ITEM, NULL);
    CdosPopupBaseMenuItem *item = CDOS_POPUP_BASE_MENU_ITEM (self);
    ActorChild child = { 0 };

    self->radio = ST_BIN (st_bin_new ());
    cdos_popup_base_menu_item_add_actor (item, CLUTTER_ACTOR (self->radio), &child);
    st_widget_set_style_class_name (ST_WIDGET (self->radio), "sound-radio");
    st_widget_add_style_class_name (ST_WIDGET (self->radio), "sound-radio-us");
    st_widget_set_track_hover (ST_WIDGET (self->radio), TRUE);
    clutter_actor_set_reactive (CLUTTER_ACTOR (self->radio), TRUE);

    self->icon_box = st_box_layout_new ();
    st_widget_set_style_class_name (self->icon_box, "sound-device-icon-box");
    cdos_popup_base_menu_item_add_actor (item, CLUTTER_ACTOR (self->icon_box), &child);

    self->icon = ST_WIDGET (st_icon_new ());
    st_widget_set_style_class_name (self->icon, "sound-device-icon");
    st_icon_set_icon_name (ST_ICON (self->icon), icon_name);
    clutter_actor_add_child (CLUTTER_ACTOR (self->icon_box), CLUTTER_ACTOR (self->icon));

    self->label = st_label_new (label);
    child.expand = TRUE;
    cdos_popup_base_menu_item_add_actor (item, CLUTTER_ACTOR (self->label), &child);
    self->id = id;
    return self;
}

AppletSoundRadioItem *
find_item_from_id (ClutterActor *container, guint id)
{
    ClutterActorIter children;
    ClutterActor *child;

    clutter_actor_iter_init (&children, container);
    while (clutter_actor_iter_next (&children, &child))
        if (APPLET_IS_SOUND_RADIO_ITEM (child) && APPLET_SOUND_RADIO_ITEM (child)->id == id)
            return APPLET_SOUND_RADIO_ITEM (child);

    return NULL;
}

void
applet_sound_radio_item_set_selected (AppletSoundRadioItem *self, gboolean selected)
{
    StWidget *radio = ST_WIDGET (self->radio);
    if (selected)
    {
        st_widget_remove_style_class_name (radio, "sound-radio-us");
        st_widget_add_style_class_name (radio, "sound-radio-s");
    }
    else
    {
        st_widget_remove_style_class_name (radio, "sound-radio-s");
        st_widget_add_style_class_name (radio, "sound-radio-us");
    }
}
