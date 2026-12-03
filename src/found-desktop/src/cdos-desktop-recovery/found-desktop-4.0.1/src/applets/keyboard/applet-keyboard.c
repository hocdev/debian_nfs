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
#include "cdos-ui-plugin.h"

#define APPLET_KEYBOARD_GET_PRIVATE(obj)      \
(G_TYPE_INSTANCE_GET_PRIVATE((obj), APPLET_TYPE_KEYBOARD, AppletKeyboardPrivate))

G_DEFINE_TYPE(AppletKeyboard, applet_keyboard, CDOS_TYPE_ICONAPPLET);

struct _AppletKeyboardPrivate
{
    gboolean        enabled;
    gboolean        is_showing;
    CdosKeyboard    *keyboard;
    const gchar     *icon_name;
    const gchar     *name;
    GSettings       *settings;
    gulong          settings_changed_id;
};

static void applet_keyboard_dispose (GObject *object);
static void applet_keyboard_finalize (GObject *object);

static AppletKeyboard *applet_keyboard_new (void);
static void applet_keyboard_on_applet_clicked (CdosApplet *self);
static void applet_keyboard_settings_on_changed (GSettings *settings, 
                                                gchar *key, 
                                                AppletKeyboard *self);

static void
applet_keyboard_init (AppletKeyboard *self)
{
    AppletKeyboardPrivate *priv;
    
    priv = self->priv = APPLET_KEYBOARD_GET_PRIVATE (self);
    priv->keyboard = cdos_ui_plugin_get_keyboard ();
    priv->icon_name = g_strdup (cdos_keyboard_get_icon_name (priv->keyboard));
    priv->name = g_strdup (cdos_keyboard_get_name(priv->keyboard));

    priv->settings = g_settings_new (A11Y_APPLICATIONS_SCHEMA);
    priv->settings_changed_id = \
            g_signal_connect (priv->settings,
                              "changed",
                              G_CALLBACK (applet_keyboard_settings_on_changed),
                              self);
    applet_keyboard_settings_on_changed (priv->settings, NULL, self);

    cdos_iconapplet_set_icon_name ((CdosIconApplet *)self, priv->icon_name);
    cdos_applet_set_applet_tooltip ((CdosApplet *)self, priv->name);
    cdos_applet_set_popup_menu_active ((CdosApplet *)self, FALSE);
    priv->is_showing = cdos_keyboard_is_showing (priv->keyboard);
}

static void
applet_keyboard_class_init (AppletKeyboardClass *klass)
{

    GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
    g_type_class_add_private (klass, sizeof (AppletKeyboardPrivate));

    gobject_class->dispose = applet_keyboard_dispose;
    gobject_class->finalize = applet_keyboard_finalize;
}

static void
applet_keyboard_dispose (GObject *object)
{

    AppletKeyboardPrivate *priv = APPLET_KEYBOARD (object)->priv;
    
    if (priv->settings_changed_id)
    {
        g_signal_handler_disconnect (priv->settings, priv->settings_changed_id);
        priv->settings_changed_id = 0;
    }
    if (priv->is_showing)
    {
        cdos_keyboard_hide (priv->keyboard);
        priv->is_showing = FALSE;
    }

    G_OBJECT_CLASS (applet_keyboard_parent_class)->dispose (object);
}

static void
applet_keyboard_finalize (GObject *object)
{
    G_OBJECT_CLASS (applet_keyboard_parent_class)->finalize (object);
}

static void 
applet_keyboard_on_applet_clicked (CdosApplet *self)
{
    AppletKeyboardPrivate *priv;
    priv = APPLET_KEYBOARD(self)->priv;
    g_print ("%s: %d\n", __func__, priv->enabled);
    if (!priv->enabled)
    {
        return ;
    }
    priv->is_showing = cdos_keyboard_is_showing (priv->keyboard);
    if (priv->is_showing)
    {
        cdos_keyboard_hide (priv->keyboard);
    } else {
        cdos_keyboard_show (priv->keyboard);
    }
}

static void
applet_keyboard_settings_on_changed (GSettings *settings, gchar *key, AppletKeyboard *self)
{
    AppletKeyboardPrivate *priv;
    priv = self->priv;
    priv->enabled = g_settings_get_boolean (priv->settings, SHOW_KEYBOARD);

    StWidget *actor = cdos_applet_get_actor ((CdosApplet *)self);
    if (priv->enabled)
    {
        clutter_actor_show (CLUTTER_ACTOR (actor));
    } else {
        clutter_actor_hide (CLUTTER_ACTOR (actor));
    }
    if (priv->keyboard)
        priv->is_showing = cdos_keyboard_is_showing (priv->keyboard);
}

static AppletKeyboard *
applet_keyboard_new (void)
{
    AppletKeyboard *keyboard ;
    keyboard = g_object_new (APPLET_TYPE_KEYBOARD, NULL);

    g_signal_connect (keyboard, "button-press-event",
                      G_CALLBACK (applet_keyboard_on_applet_clicked),
                      keyboard);

    return keyboard;
}

CdosApplet*
applet_keyboard_main (MetaData *metadata, StSide orientation, gfloat panel_height, gchar *instance_id)
{
    static AppletKeyboard *keyboard;
    if (keyboard == NULL)
    {
        keyboard = applet_keyboard_new ();
    }
    cdos_iconapplet_reset_for_systray ((CdosIconApplet *)keyboard);
    return (CdosApplet *)keyboard;
}

