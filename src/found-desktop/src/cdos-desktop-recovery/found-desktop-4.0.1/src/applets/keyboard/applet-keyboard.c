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
#include "applet-keyboard.h"
#include "cdos-keyboard-manager.h"
#include <glib/gi18n.h>

#define KEYBOARD_SCHEMA "org.cdos.desktop.a11y.applications"
#define KEYBOARD_ENABLED "screen-keyboard-enabled"

struct _AppletKeyboardPrivate
{
    GSettings *settings;
    gulong changed_id;
};

G_DEFINE_TYPE_WITH_PRIVATE (AppletKeyboard, applet_keyboard, CDOS_TYPE_ICONAPPLET)

static void
update_visibility (GSettings *settings, const gchar *key, AppletKeyboard *self)
{
    ClutterActor *actor = CLUTTER_ACTOR (cdos_applet_get_actor (CDOS_APPLET (self)));

    if (g_settings_get_boolean (settings, KEYBOARD_ENABLED))
        clutter_actor_show (actor);
    else
        clutter_actor_hide (actor);
}

static gboolean
on_press (ClutterActor *actor, ClutterEvent *event, AppletKeyboard *self)
{
    if (clutter_event_get_button (event) != CLUTTER_BUTTON_PRIMARY)
        return CLUTTER_EVENT_PROPAGATE;

    cdos_keyboard_manager_toggle_keyboard ();
    return CLUTTER_EVENT_STOP;
}

static void
applet_keyboard_dispose (GObject *object)
{
    AppletKeyboard *self = APPLET_KEYBOARD (object);
    if (self->priv->settings)
    {
        g_clear_signal_handler (&self->priv->changed_id, self->priv->settings);
        g_clear_object (&self->priv->settings);
    }
    G_OBJECT_CLASS (applet_keyboard_parent_class)->dispose (object);
}

static void
applet_keyboard_class_init (AppletKeyboardClass *klass)
{
    G_OBJECT_CLASS (klass)->dispose = applet_keyboard_dispose;
}

static void
applet_keyboard_init (AppletKeyboard *self)
{
    self->priv = applet_keyboard_get_instance_private (self);
    self->priv->settings = g_settings_new (KEYBOARD_SCHEMA);
    self->priv->changed_id =
        g_signal_connect (self->priv->settings, "changed", G_CALLBACK (update_visibility), self);

    update_visibility (self->priv->settings, KEYBOARD_ENABLED, self);
    cdos_applet_set_popup_menu_active (CDOS_APPLET (self), FALSE);
    cdos_iconapplet_set_icon_name (CDOS_ICONAPPLET (self), "found-screen-keyboard");
    cdos_iconapplet_set_icon_size (CDOS_ICONAPPLET (self), 16);
    cdos_applet_set_applet_tooltip (CDOS_APPLET (self), _("Screen Keyboard"));
}

CdosApplet *
applet_keyboard_main (void)
{
    static CdosApplet *applet;
    if (!applet)
    {
        applet = g_object_new (APPLET_TYPE_KEYBOARD, NULL);
        g_signal_connect (applet, "button-press-event", G_CALLBACK (on_press), applet);
        g_object_add_weak_pointer (G_OBJECT (applet), (gpointer *) &applet);
    }
    return applet;
}
