#include "cdos-extension-type.h"

G_DEFINE_TYPE (CdosExtensionType, cdos_extension_type, G_TYPE_OBJECT);

enum
{
    PROP_TYPE_NAME = 1,
    PROP_TYPE_FOLDER,
    NUM_TYPE_PROP
};

static GParamSpec *properties[NUM_TYPE_PROP] = {
    NULL,
};

static void
cdos_extension_type_set_property (GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec)
{
    CdosExtensionType *extension_type;
    extension_type = CDOS_EXTENSION_TYPE (object);

    switch (prop_id)
    {
        case PROP_TYPE_NAME:
            extension_type->name = g_strdup (g_value_get_string (value));
            break;
        case PROP_TYPE_FOLDER:
            extension_type->folder = g_strdup (g_value_get_string (value));
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
            break;
    }
}

static void
cdos_extension_type_get_property (GObject *gobject, guint prop_id, GValue *value, GParamSpec *pspec)
{
    CdosExtensionType *self = CDOS_EXTENSION_TYPE (gobject);

    switch (prop_id)
    {
        case PROP_TYPE_NAME:
            g_value_set_string (value, self->name);
            break;

        case PROP_TYPE_FOLDER:
            g_value_set_string (value, self->folder);

        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID (gobject, prop_id, pspec);
            break;
    }
}
static void
cdos_extension_type_dispose (GObject *object)
{
    G_OBJECT_CLASS (cdos_extension_type_parent_class)->dispose (object);
}
static void
cdos_extension_type_finalize (GObject *object)
{
    G_OBJECT_CLASS (cdos_extension_type_parent_class)->finalize (object);
}

static void
cdos_extension_type_init (CdosExtensionType *self)
{
}

static void
cdos_extension_type_class_init (CdosExtensionTypeClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS (klass);

    object_class->set_property = cdos_extension_type_set_property;
    object_class->get_property = cdos_extension_type_get_property;
    object_class->finalize = cdos_extension_type_finalize;
    object_class->dispose = cdos_extension_type_dispose;

    properties[PROP_TYPE_NAME] = g_param_spec_string (
        "type_name", "extension type name", "a property of extension type", NULL, G_PARAM_WRITABLE);

    properties[PROP_TYPE_FOLDER] = g_param_spec_string (
        "type_folder", "extension type folder", "a porperty of extension type", NULL, G_PARAM_WRITABLE);

    g_object_class_install_properties (object_class, NUM_TYPE_PROP, properties);


    // TODO: signal
}

/**
 * cdos_extension_type_new:
 * @type: extension type
 *
 * 新建一个 #CdosExtensionType 类的实例。
 *
 * Returns: 返回一个 #CdosExtensionType 的实例。
 */
CdosExtensionType *
cdos_extension_type_new (gint type)
{
    CdosExtensionType *extension_type;

    switch (type)
    {
        case TYPE_EXTENSION:
            extension_type =
                g_object_new (CDOS_TYPE_EXTENSION_TYPE, "type_name", "Extension", "type_folder", "extensions", NULL);
            break;
        case TYPE_APPLET:
            extension_type =
                g_object_new (CDOS_TYPE_EXTENSION_TYPE, "type_name", "Applet", "type_folder", "applets", NULL);
            break;
        case TYPE_DESKLET:
            extension_type =
                g_object_new (CDOS_TYPE_EXTENSION_TYPE, "type_name", "Desklet", "type_folder", "desklets", NULL);
            break;
        default:
            return NULL;
    }

    return CDOS_EXTENSION_TYPE (extension_type);
}
