#ifndef __CDOS_EXTENSION_TYPE_H__
#define __CDOS_EXTENSION_TYPE_H__

#include <glib.h>
#include <glib-object.h>
#include <gio/gio.h>

G_BEGIN_DECLS

GType cdos_extension_type_get_type (void);

#define CDOS_TYPE_EXTENSION_TYPE (cdos_extension_type_get_type ())
#define CDOS_EXTENSION_TYPE(obj) (G_TYPE_CHECK_INSTANCE_CAST ((obj), CDOS_TYPE_EXTENSION_TYPE, CdosExtensionType))
#define CDOS_IS_EXTENSION_TYPE(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), CDOS_TYPE_EXTENSION_TYPE))

typedef struct _CdosExtensionType CdosExtensionType;
typedef struct _CdosExtensionTypeClass CdosExtensionTypeClass;

struct _CdosExtensionType
{
    GObject parent_instance;

    gchar *name;
    gchar *folder;
    /* Maps role --> CdosExtension object */
    GSList *roles;
};

struct _CdosExtensionTypeClass
{
    GObjectClass parent_class;
};

// clang-format off
typedef enum {
    TYPE_EXTENSION,
    TYPE_APPLET,
    TYPE_DESKLET,
    TYPE_NUM
} ExtensionType;
// clang-format on

CdosExtensionType *cdos_extension_type_new (gint type);

G_END_DECLS

#endif /* __CDOS_EXTENSION_TYPE_H__ */
