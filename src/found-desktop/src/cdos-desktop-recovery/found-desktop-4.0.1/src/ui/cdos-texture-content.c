/*
 * SECTION:  cdos-texture-content.c
 * @Title: cdos-texture-content.c
 * @Short_Description:  
 */
#include <clutter/clutter.h>
#include "cdos-texture-content.h"

struct _CdosTextureContent
{
    GObject parent;
};

typedef struct _CdosTextureContentPrivate
{
    CoglTexture *texture;
}CdosTextureContentPrivate;

static void clutter_content_interface_init (ClutterContentInterface *iface);

G_DEFINE_TYPE_WITH_CODE (CdosTextureContent, cdos_texture_content, G_TYPE_OBJECT,
                         G_ADD_PRIVATE (CdosTextureContent)
                         G_IMPLEMENT_INTERFACE (CLUTTER_TYPE_CONTENT, clutter_content_interface_init))

static gboolean
cdos_texture_content_get_preferred_size (ClutterContent *content,
                                         gfloat         *width,
                                         gfloat         *height)
{
    CdosTextureContent *self = CDOS_TEXTURE_CONTENT (content);
    CdosTextureContentPrivate *priv = cdos_texture_content_get_instance_private (self);

    if (priv->texture == NULL)
        return FALSE;

    if (width != NULL)
        *width = cogl_texture_get_width (priv->texture);

    if (height != NULL)
        *height = cogl_texture_get_height (priv->texture);

    return TRUE;
}

static void
cdos_texture_content_paint_content (ClutterContent      *content,
                                    ClutterActor        *actor,
                                    ClutterPaintNode    *root,
                                    ClutterPaintContext *paint_context)
{ 
    CdosTextureContent *self = CDOS_TEXTURE_CONTENT (content);
    CdosTextureContentPrivate *priv = cdos_texture_content_get_instance_private (self);
    ClutterPaintNode *node;

    if (priv->texture == NULL)
        return;

    ClutterScalingFilter min_filter, mag_filter;
    clutter_actor_get_content_scaling_filters (actor, &min_filter, &mag_filter);
    node = clutter_texture_node_new (priv->texture, NULL, min_filter, mag_filter);
    clutter_paint_node_set_static_name (node, "Texture Content");
    clutter_paint_node_add_child (root, node);
    ClutterActorBox box;
    clutter_actor_get_content_box (actor, &box);
    clutter_paint_node_add_rectangle (node, &box);
    clutter_paint_node_unref (node);
}

static void
clutter_content_interface_init (ClutterContentInterface *iface)
{
    iface->get_preferred_size = cdos_texture_content_get_preferred_size;
    iface->paint_content = cdos_texture_content_paint_content;
}

static void
cdos_texture_content_init (CdosTextureContent *self)
{

}

static void
cdos_texture_content_class_init (CdosTextureContentClass *klass)
{

}
