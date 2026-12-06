#include "config.h"

#include <gio/gio.h>
#include <glib/gi18n.h>

#include "applet-feedback.h"
#include "cdos-popup-menu.h"
#include "st.h"

typedef struct _CdosFeedback CdosFeedback;
typedef struct _CdosFeedbackClass CdosFeedbackClass;

struct _CdosFeedback
{
    CdosIconApplet parent_instance;
    gpointer priv;
};

struct _CdosFeedbackClass
{
    CdosIconAppletClass parent_class;
};

G_DEFINE_TYPE (CdosFeedback, cdos_feedback, CDOS_TYPE_ICONAPPLET)

static void
cdos_feedback_class_init (CdosFeedbackClass *klass)
{
}

static void
cdos_feedback_init (CdosFeedback *self)
{
}

static void
add_contact_line (ClutterActor *parent, const gchar *text,
                  const gchar *icon_name, gboolean markup)
{
    if (!text || !*text)
        return;

    StWidget *row = st_box_layout_new ();
    st_widget_set_style_class_name (row, "feedback-context-box");
    clutter_actor_add_child (parent, CLUTTER_ACTOR (row));
    if (icon_name)
    {
        StIcon *icon = ST_ICON (st_icon_new ());
        st_icon_set_icon_name (icon, icon_name);
        st_icon_set_icon_size (icon, 16);
        clutter_actor_add_child (CLUTTER_ACTOR (row), CLUTTER_ACTOR (icon));
    }
    StLabel *label = ST_LABEL (st_label_new (text));
    st_widget_set_style_class_name (ST_WIDGET (label), "feedback-context-label");
    if (markup)
    {
        ClutterText *clutter_text = CLUTTER_TEXT (st_label_get_clutter_text (label));
        clutter_text_set_line_wrap (clutter_text, TRUE);
        clutter_text_set_use_markup (clutter_text, TRUE);
        clutter_text_set_ellipsize (clutter_text, PANGO_ELLIPSIZE_NONE);
    }
    clutter_actor_add_child (CLUTTER_ACTOR (row), CLUTTER_ACTOR (label));
}

CdosApplet *
applet_feedback_main (MetaData *metadata, StSide orientation)
{
    GSettingsSchemaSource *source = g_settings_schema_source_get_default ();
    g_autoptr(GSettingsSchema) schema = source ?
        g_settings_schema_source_lookup (source, "org.cdos", TRUE) : NULL;
    if (!schema || !g_settings_schema_has_key (schema, "enable-feedback"))
        return NULL;

    g_autoptr(GSettings) settings = g_settings_new_full (schema, NULL, NULL);
    if (!g_settings_get_boolean (settings, "enable-feedback"))
        return NULL;

    CdosApplet *applet = g_object_new (cdos_feedback_get_type (), "orientation", orientation, NULL);
    cdos_applet_set_popup_menu_active (applet, TRUE);
    cdos_iconapplet_set_icon_name (CDOS_ICONAPPLET (applet), "found-feedback");
    cdos_iconapplet_set_icon_size (CDOS_ICONAPPLET (applet), 16);
    cdos_applet_set_applet_tooltip (applet, _("Contact Us"));

    CdosPopupMenu *menu = cdos_applet_get_popup_menu (applet);
    ClutterActor *box = CLUTTER_ACTOR (cdos_popup_menu_base_get_box (CDOS_POPUP_MENU_BASE (menu)));
    st_box_layout_set_vertical (ST_BOX_LAYOUT (box), TRUE);
    StWidget *title_box = st_box_layout_new ();
    st_widget_set_style_class_name (title_box, "feedback-title-box");
    StWidget *title = st_label_new (_("Contact Us"));
    st_widget_set_style_class_name (title, "feedback-title-font");
    clutter_actor_add_child (CLUTTER_ACTOR (title_box), CLUTTER_ACTOR (title));
    clutter_actor_add_child (box, CLUTTER_ACTOR (title_box));

    gboolean use_local_config = g_file_test ("/etc/desktop/feedback", G_FILE_TEST_IS_REGULAR);
    const gchar *config = use_local_config ? "/etc/desktop/feedback"
        : "/usr/share/found-desktop/data/feedback";
    g_autoptr(GKeyFile) contacts = g_key_file_new ();
    if (!g_key_file_load_from_file (contacts, config, G_KEY_FILE_KEEP_TRANSLATIONS, NULL))
    {
        add_contact_line (box, _("No support contacts have been configured."), NULL, FALSE);
        return applet;
    }

    g_auto(GStrv) groups = g_key_file_get_groups (contacts, NULL);
    StWidget *columns = st_box_layout_new ();
    clutter_actor_add_child (box, CLUTTER_ACTOR (columns));
    for (guint i = 0; groups[i]; ++i)
    {
        const gchar *group = groups[i];
        g_autofree gchar *comment = g_key_file_get_locale_string (contacts, group, "Comment", NULL, NULL);
        g_autofree gchar *company = g_key_file_get_locale_string (contacts, group, "CompanyName", NULL, NULL);
        g_autofree gchar *telephone = g_key_file_get_string (contacts, group, "Telephone", NULL);
        g_autofree gchar *mail = g_key_file_get_string (contacts, group, "Mail", NULL);
        g_autofree gchar *qr = g_key_file_get_string (contacts, group, "QRCode", NULL);
        g_autofree gchar *qr_text = g_key_file_get_locale_string (contacts, group, "QRCodeText", NULL, NULL);
        g_autofree gchar *tel_line = telephone ? g_strconcat (_("Tel:"), telephone, NULL) : NULL;
        g_autofree gchar *mail_line = mail ? g_strconcat (_("E-Mail:"), mail, NULL) : NULL;

        StWidget *column = st_box_layout_new ();
        st_box_layout_set_vertical (ST_BOX_LAYOUT (column), TRUE);
        ClutterActor *contact = CLUTTER_ACTOR (column);
        clutter_actor_add_child (CLUTTER_ACTOR (columns), contact);
        add_contact_line (contact, comment, NULL, TRUE);
        add_contact_line (contact, company, NULL, FALSE);
        add_contact_line (contact, tel_line, "found-feedback-tel", FALSE);
        add_contact_line (contact, mail_line, "found-feedback-mail", FALSE);
        if (qr && *qr)
        {
            StWidget *image_box = st_box_layout_new ();
            st_widget_set_style_class_name (image_box, "feedback-pic-box");
            g_autoptr(GFile) file = g_file_new_for_path (qr);
            g_autoptr(GIcon) icon = g_file_icon_new (file);
            StIcon *image = ST_ICON (st_icon_new ());
            st_icon_set_gicon (image, icon);
            st_icon_set_icon_size (image, use_local_config ? 192 : 128);
            clutter_actor_add_child (CLUTTER_ACTOR (image_box), CLUTTER_ACTOR (image));
            clutter_actor_add_child (contact, CLUTTER_ACTOR (image_box));
            add_contact_line (contact, qr_text, NULL, FALSE);
        }
    }

    return applet;
}
