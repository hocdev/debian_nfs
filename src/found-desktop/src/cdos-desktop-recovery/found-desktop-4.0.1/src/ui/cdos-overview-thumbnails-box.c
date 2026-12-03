#define CLUTTER_DISABLE_DEPRECATION_WARNINGS

#include <math.h>
#include <stddef.h>
#include <glib/gi18n.h>
#include <meta/window.h>
#include <meta/workspace.h>

#include "glib-2.62.h"

#include "cdos-overview-thumbnails-box.h"
#include "cdos-overview-workspace-thumbnail.h"
#include "cdos-window-manager.h"
#include "cdos-layout-manager.h"
#include "cdos-window-overlay.h"
#include "cdos-base-util.h"
#include "cdos-workspace.h"

#include "cdos-global.h"


/**
 * SECTION:cdos-overview-thumbnails-box
 * @Title: CdosOverviewThumbnailsBox
 * @Short_description: 存放工作区缩略图的容器
 *
 * CdosOverviewThumbnailsBox 用于工作区的展示方式，目前工作区默认按横排显示，
 * 通过修改 org.cdos.workspace-overview-view-as-grid 的值，可以网格显示工作区缩略图
 * 成员 thumnbnails 保存系统中所有的 CdosOverviewWorkspaceThumbnail 对象，默认有四个工作区，也就是四个工作区缩略图
 */
typedef struct
{
    gpointer param1;
    gpointer param2;

} Params_overview;

enum
{
    PROP_0,
    PROP_SCALE
};

// The maximum size of a thumbnail is 1/8 the width and height of the screen
#define MAX_THUMBNAIL_SCALE 0.9
#define MAX_WORKSPACE_THUMBNAILS 4

#define POINTER_LEAVE_MILLISECONDS_GRACE 500
#define POINTER_ENTER_MILLISECONDS_GRACE 150

#define RESCALE_ANIMATION_TIME 200

struct _CdosOverviewThumbnailsBox
{
    StWidget parent;

    GPtrArray *thumbnails;        //类型為CdosOverviewWorkspaceThumbnail
    ClutterActorBox box;
    MetaRectangle porthole;
    ClutterActor *add_workspace_box;
    StButton *add_workspace_button;
    ClutterActor *add_caption_box;
    StLabel *add_caption;
    CdosOverviewWorkspaceThumbnail *lastActiveWorkspace;

    CdosOverviewWorkspaceThumbnail *lastHovered;

    gint kb_thumbnail_index;
    guint allocId;

    gulong switchWorkspaceNotifyId;
    gulong workspaceAddedId;
    gulong workspaceRemovedId;
};

struct _CdosOverviewThumbnailsBoxClass
{
    StWidgetClass parent_class;
};

G_DEFINE_TYPE  (CdosOverviewThumbnailsBox, cdos_overview_thumbnails_box, ST_TYPE_WIDGET);
G_STATIC_ASSERT (offsetof (CdosOverviewThumbnailsBox, add_workspace_box) == 0x50);
G_STATIC_ASSERT (offsetof (CdosOverviewThumbnailsBox, add_caption) == 0x68);
G_STATIC_ASSERT (offsetof (CdosOverviewThumbnailsBox, kb_thumbnail_index) == 0x80);
G_STATIC_ASSERT (offsetof (CdosOverviewThumbnailsBox, switchWorkspaceNotifyId) == 0x88);
G_STATIC_ASSERT (sizeof (CdosOverviewThumbnailsBox) == 160);

static void
request_new_workspace (StButton *button, gint mouse_button, CdosOverviewThumbnailsBox *self)
{
    CdosGlobal *shell = cdos_global_get ();
    MetaWorkspaceManager *manager = cdos_global_get_workspace_manager (shell);
    if (meta_workspace_manager_get_n_workspaces (manager) < MAX_WORKSPACE_THUMBNAILS)
        meta_workspace_manager_append_new_workspace (manager, FALSE, cdos_global_get_current_time (shell));
}

static void
allocate_caption (ClutterActor *caption, gfloat x, gfloat y, gfloat width, ClutterAllocationFlags flags)
{
    gfloat height = 0;
    clutter_actor_get_preferred_height (caption, width, NULL, &height);
    ClutterActorBox bounds = { x, y - height, x + width, y };
    clutter_actor_allocate (caption, &bounds, flags);
}

static void
refresh_workspace_controls (CdosOverviewThumbnailsBox *self)
{
    guint count = self->thumbnails->len;
    for (guint i = 0; i < count; i++)
    {
        CdosOverviewWorkspaceThumbnail *thumbnail = self->thumbnails->pdata[i];
        g_autofree gchar *name = g_strdup_printf ("%s%u", _("Workspace"), i + 1);
        st_label_set_text (thumbnail->caption, name);
        if (count > 1)
            clutter_actor_show (CLUTTER_ACTOR (thumbnail->close_button));
        else
            clutter_actor_hide (CLUTTER_ACTOR (thumbnail->close_button));
    }

    if (count < MAX_WORKSPACE_THUMBNAILS)
    {
        clutter_actor_show (self->add_workspace_box);
        clutter_actor_show (self->add_caption_box);
    }
    else
    {
        clutter_actor_hide (self->add_workspace_box);
        clutter_actor_hide (self->add_caption_box);
    }

    clutter_actor_queue_relayout (CLUTTER_ACTOR (self));
}

static void
getPreferredWidth (CdosOverviewThumbnailsBox *self,
                   gfloat *forHeight,
                   gfloat *min_size,
                   gfloat *natural_size)
{
    if (self->thumbnails == NULL)
        return;

    gdouble spacing;
    spacing = st_theme_node_get_length (st_widget_get_theme_node (ST_WIDGET (self)), "spacing" );

    guint nWorkspaces;
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);
    nWorkspaces = MAX (1, meta_workspace_manager_get_n_workspaces (wsm));
    if (nWorkspaces < MAX_WORKSPACE_THUMBNAILS)
        nWorkspaces++;
    gfloat totalSpacing;
    totalSpacing = (nWorkspaces - 1) * spacing;

    CdosLayoutManager *layout_manager = cdos_layout_manager_get_default ();
    const MetaRectangle *rect;
    rect = cdos_layout_manager_get_primary_monitor (layout_manager);

    gfloat width;
    width = rect->width * thumbnail_box_scale * cdos_global_get_ui_scale (global);

    *min_size = totalSpacing;
    *natural_size = width * nWorkspaces + totalSpacing;
}

static void
getPreferredHeight (CdosOverviewThumbnailsBox *self,
                    gfloat *forWidth,
                    gfloat *min_size,
                    gfloat *natural_size)
{
    if (self->thumbnails == NULL)
        return;

    gdouble spacing = st_theme_node_get_length (st_widget_get_theme_node (ST_WIDGET (self)), "spacing" );

    guint nWorkspaces;
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);
    nWorkspaces = MAX (1, meta_workspace_manager_get_n_workspaces (wsm));
    if (nWorkspaces < MAX_WORKSPACE_THUMBNAILS)
        nWorkspaces++;
    gfloat totalSpacing;
    totalSpacing = (nWorkspaces - 1) * spacing;

    CdosLayoutManager *layout_manager = cdos_layout_manager_get_default ();
    const MetaRectangle *rect = cdos_layout_manager_get_primary_monitor (layout_manager);

    gfloat avail;
    avail = *forWidth - totalSpacing;

    gfloat scale;
    scale = (avail / nWorkspaces) / rect->width;
    scale = min (scale, thumbnail_box_scale);

    gfloat caption_height = 0;
    clutter_actor_get_preferred_height (self->add_caption_box, -1, NULL, &caption_height);
    gfloat height = rect->height * scale + caption_height;

    *min_size = height;
    *natural_size = height;
}

static void
allocate (CdosOverviewThumbnailsBox *self, ClutterActorBox *box, ClutterAllocationFlags flags)
{
    if (self->thumbnails == NULL) // not visible
        return;

    CdosLayoutManager *layout = cdos_layout_manager_get_default ();
    const MetaRectangle *primary = cdos_layout_manager_get_primary_monitor (layout);

    self->box = *box;

    gdouble spacing = st_theme_node_get_length (st_widget_get_theme_node (ST_WIDGET (self)), "spacing" );
    spacing = max (spacing, 5.0);

    guint nWorkspaces = self->thumbnails->len;
    guint columns = nWorkspaces + (nWorkspaces < MAX_WORKSPACE_THUMBNAILS);
    gfloat total_spacing = (columns + 1) * spacing;
    gfloat available_width = MAX (0, clutter_actor_box_get_width (box) - total_spacing);
    gfloat scale = MIN (thumbnail_box_scale, available_width / (columns * primary->width));
    gfloat width = primary->width * scale;
    gfloat height = primary->height * scale;
    gfloat caption_height = 0;
    clutter_actor_get_preferred_height (self->add_caption_box, width, NULL, &caption_height);
    gfloat x = (clutter_actor_box_get_width (box) - (columns * width + (columns - 1) * spacing)) / 2;
    gfloat y = MAX (caption_height, (clutter_actor_box_get_height (box) - height + caption_height) / 2);

    for (guint i = 0; i < nWorkspaces; i++)
    {
        CdosOverviewWorkspaceThumbnail *thumbnail = self->thumbnails->pdata[i];
        ClutterActorBox thumbnail_box = { x, y, x + primary->width, y + primary->height };
        clutter_actor_set_scale (CLUTTER_ACTOR (thumbnail), scale, scale);
        clutter_actor_allocate (CLUTTER_ACTOR (thumbnail), &thumbnail_box, flags);
        allocate_caption (thumbnail->caption_box, x, y, width, flags);

        if (nWorkspaces > 1)
        {
            gfloat size = 0;
            ClutterActor *button = CLUTTER_ACTOR (thumbnail->close_button);
            clutter_actor_get_preferred_width (button, -1, NULL, &size);
            ClutterActorBox close_box = { x + width - size / 2, y - size / 2,
                                          x + width + size / 2, y + size / 2 };
            clutter_actor_allocate (button, &close_box, flags);
        }
        x += spacing + width;
    }
    if (nWorkspaces < MAX_WORKSPACE_THUMBNAILS)
    {
        ClutterActorBox add_box = { x, y, x + width, y + height };
        clutter_actor_allocate (self->add_workspace_box, &add_box, flags);
        allocate_caption (self->add_caption_box, x, y, width, flags);
    }
}

//尚未完成 source类型未知
/*
static gboolean background_acceptDrop (CdosOverviewThumbnailsBox *self, void *source, ClutterActor *actor, gint x, gint y, guint time) {
    MetaWindow *metaWindow = source->metaWindow;

    //这句不懂
    if (background_handleDragOver (self, source, actor, x, y, time) == DRAG_MOTION_RESULT_MOVE_DROP) {
                CdosDraggable *draggable = source._draggable;

                ClutterActor *parent = clutter_actor_get_parent (actor);
        clutter_actor_remove_child (parent, actor);

                draggable._dragOrigParent.add_actor(actor);
        clutter_actor_add_child ();

                clutter_actor_set_opacity (actor, draggable._dragOrigOpacity);

                meta_window_stick (metaWindow);

                return TRUE;
    }
    return FALSE;
}
*/

static void
onScrollEvent (GObject *gobject, ClutterEvent *event, gpointer user_data)
{
    switch (clutter_event_get_scroll_direction (event))
    {
        case CLUTTER_SCROLL_UP:
            cdos_wm_action_move_workspace_up ();
            break;

        case CLUTTER_SCROLL_DOWN:
            cdos_wm_action_move_workspace_up ();
            break;
        default:
            break;
    }
}

static void
activateSelectedWorkspace (CdosOverviewThumbnailsBox *self)
{
    CdosOverviewWorkspaceThumbnail *thumbnail;
    thumbnail = self->thumbnails->pdata[self->kb_thumbnail_index];
    cdos_overview_workspace_thumbnail_activate_workspace (thumbnail);
}

static gboolean
selectNextWorkspace (CdosOverviewThumbnailsBox *self, guint symbol)
{
    gint prev_index = self->kb_thumbnail_index;

    guint n_columns;
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);
    n_columns = meta_workspace_manager_get_n_workspaces (wsm);

    gint next_index = prev_index;
    switch (symbol)
    {
        case CLUTTER_KEY_Right:
        case CLUTTER_KEY_Down:
            next_index = prev_index + 1;
            if (next_index == n_columns)
                next_index = 0;
            break;
        case CLUTTER_KEY_Left:
        case CLUTTER_KEY_Up:
            next_index = prev_index - 1;
            if (next_index < 0)
                next_index = n_columns - 1;
            break;
        default:
            break;
    }

    if (next_index >= 0)
    {
        self->kb_thumbnail_index = next_index;
    }
    CdosOverviewWorkspaceThumbnail *thumbnail;
    thumbnail = self->thumbnails->pdata[self->kb_thumbnail_index];
    clutter_actor_grab_key_focus ((ClutterActor *)thumbnail);

    return FALSE;
}

static void
activeWorkspaceChanged (CdosBaseWM *cdos_base_wm,
                        gint from,
                        gint to,
                        gint direction,
                        CdosOverviewThumbnailsBox *self)
{
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);

    MetaWorkspace *activeWorkspace = meta_workspace_manager_get_active_workspace (wsm);
    MetaWorkspace *lastActiveWorkspace = meta_workspace_manager_get_workspace_by_index (wsm, from);

    for (int i = 0; i < self->thumbnails->len; i++)
    {
        CdosOverviewWorkspaceThumbnail *th = self->thumbnails->pdata[i];
        if (th->metaWorkspace == activeWorkspace)
            th->isActive = TRUE;

        else if (th->metaWorkspace == lastActiveWorkspace)
        {
            th->isActive = FALSE;
            cdos_overview_workspace_thumbnail_shade (th, TRUE);
        }
        gint m = max (to, from);
        if (i >= m)
            break;
        i++;
    }

    self->kb_thumbnail_index = to;
}

//判断是否為内部事件
static gboolean
isInternalEvent (CdosOverviewWorkspaceThumbnail *thumbnail, ClutterActor *actor, ClutterEvent *event)
{

    ClutterActor *relatedActor = clutter_event_get_related (event);

    return actor == relatedActor || clutter_actor_contains (CLUTTER_ACTOR (thumbnail), relatedActor);
}

static gboolean
onThumbnailMotionEvent (ClutterActor *actor,
                        ClutterEvent *event,
                        CdosOverviewThumbnailsBox *self)
{
    CdosOverviewWorkspaceThumbnail *thumbnail = CDOS_OVERVIEW_WORKSPACE_THUMBNAIL (actor);

    if (!thumbnail->hovering)
    {
        thumbnail->hovering = TRUE;
        self->lastHovered = thumbnail;
        cdos_overview_workspace_thumbnail_highlight (thumbnail);
        for (int i = 0; i < self->thumbnails->len; i++)
        {
            CdosOverviewWorkspaceThumbnail *th = self->thumbnails->pdata[i];
            if (th == thumbnail)
            {
                self->kb_thumbnail_index = i;
                break;
            }
        }
    }
    return TRUE;
}

static gboolean
onThumbnailLeaveEvent (ClutterActor *actor,
                       ClutterEvent *event,
                       CdosOverviewThumbnailsBox *self)
{
    CdosOverviewWorkspaceThumbnail *thumbnail = CDOS_OVERVIEW_WORKSPACE_THUMBNAIL (actor);

    if (thumbnail->hovering && !isInternalEvent (thumbnail, actor, event))
    {
        thumbnail->hovering = FALSE;
        if (thumbnail->isActive == FALSE)
            cdos_overview_workspace_thumbnail_shade (thumbnail, TRUE);
    }
    return FALSE;
}

static void
on_thumbnail_key_focus_in (ClutterActor *actor,
                           CdosOverviewThumbnailsBox *self)
{
    CdosOverviewWorkspaceThumbnail *thumbnail = CDOS_OVERVIEW_WORKSPACE_THUMBNAIL (actor);

    if (!thumbnail->hovering)
    {
        thumbnail->hovering = TRUE;
        self->lastHovered = thumbnail;
        cdos_overview_workspace_thumbnail_highlight (thumbnail);
        for (int i = 0; i < self->thumbnails->len; i++)
        {
            CdosOverviewWorkspaceThumbnail *th = self->thumbnails->pdata[i];
            if (th == thumbnail)
            {
                self->kb_thumbnail_index = i;
                break;
            }
        }
    }
}

static void
on_thumbnail_key_focus_out (ClutterActor *actor,
                            CdosOverviewThumbnailsBox *self)
{
    CdosOverviewWorkspaceThumbnail *thumbnail = CDOS_OVERVIEW_WORKSPACE_THUMBNAIL (actor);

    if (thumbnail->hovering)
    {
        thumbnail->hovering = FALSE;
        if (thumbnail->isActive == FALSE)
            cdos_overview_workspace_thumbnail_shade (thumbnail, TRUE);
    }
}

static void
addThumbnails (CdosOverviewThumbnailsBox *self, gint start, gint count)
{
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);

    gint k;
    for (k = start; k < start + count; k++)
    {
        MetaWorkspace *metaWorkspace = meta_workspace_manager_get_workspace_by_index (wsm, k);
        CdosOverviewWorkspaceThumbnail *thumbnail = cdos_overview_workspace_thumbnail_new (metaWorkspace);

        g_ptr_array_add (self->thumbnails, thumbnail);

        if (metaWorkspace == meta_workspace_manager_get_active_workspace (wsm))
        {
            self->lastActiveWorkspace = thumbnail;
            //cdos_overview_workspace_thumbnail_set_active (thumbnail, TRUE);
        }

        _add_actor (self, thumbnail);
        clutter_actor_add_child (CLUTTER_ACTOR (self), thumbnail->caption_box);
        clutter_actor_add_child (CLUTTER_ACTOR (self), CLUTTER_ACTOR (thumbnail->close_button));

        //        g_signal_connect (thumbnail, "drag-over", G_CALLBACK (onThumbnailDragOver), self);

        // We want to ignore spurious events caused by animations
        // (when the contents are moving and not the pointer).
        //thumbnail->pointerTracker = cdos_pointer_tracker_new ();

        g_signal_connect (thumbnail, "motion-event", G_CALLBACK (onThumbnailMotionEvent), self);
        g_signal_connect (thumbnail, "leave-event", G_CALLBACK (onThumbnailLeaveEvent), self);
        g_signal_connect (thumbnail, "key-focus-in", G_CALLBACK (on_thumbnail_key_focus_in), self);
        g_signal_connect (thumbnail, "key-focus-out", G_CALLBACK (on_thumbnail_key_focus_out), self);
    }
    refresh_workspace_controls (self);
}

static void
onWorkspaceAdded (MetaWorkspaceManager *manager, gint index, CdosOverviewThumbnailsBox *self)
{
    addThumbnails (self, index, 1);
}

static void
onWorkspaceRemoved (MetaWorkspaceManager *manager, gint index, CdosOverviewThumbnailsBox *self)
{
    if (index < 0 || (guint) index >= self->thumbnails->len)
        return;
    CdosOverviewWorkspaceThumbnail *thumbnail = self->thumbnails->pdata[index];
    if (self->lastActiveWorkspace == thumbnail)
        self->lastActiveWorkspace = NULL;
    if (self->lastHovered == thumbnail)
        self->lastHovered = NULL;
    g_ptr_array_remove_index (self->thumbnails, index);
    clutter_actor_destroy (CLUTTER_ACTOR (thumbnail));
    self->kb_thumbnail_index = meta_workspace_manager_get_active_workspace_index (manager);
    refresh_workspace_controls (self);
}

static void
thumbnails_box_disconnect_signals (CdosOverviewThumbnailsBox *self)
{
    CdosBaseWM *cdos_base_wm = cdos_global_get_window_manager (cdos_global_get ());
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);

    g_clear_signal_handler(&self->switchWorkspaceNotifyId, cdos_base_wm);

    g_clear_signal_handler (&self->workspaceAddedId, wsm);
    g_clear_signal_handler (&self->workspaceRemovedId, wsm);
}

static void
cdos_overview_thumbnails_box_dispose (GObject *object)
{
    CdosOverviewThumbnailsBox *self = CDOS_OVERVIEW_THUMBNAILS_BOX (object);
    thumbnails_box_disconnect_signals (self);

    if(self->thumbnails)
    {
        g_ptr_array_foreach (self->thumbnails, (GFunc)clutter_actor_destroy, NULL);
        g_ptr_array_free (self->thumbnails, TRUE);
        self->thumbnails = NULL;
    }

    G_OBJECT_CLASS (cdos_overview_thumbnails_box_parent_class)->dispose (object);
}

static void
cdos_overview_thumbnails_box_finalize (GObject *object)
{
    G_OBJECT_CLASS (cdos_overview_thumbnails_box_parent_class)->finalize (object);
}

static void
cdos_overview_thumbnails_box_allocate (ClutterActor           *self,
                                       const ClutterActorBox  *box,
                                       ClutterAllocationFlags  flags)
{
  StThemeNode *theme_node;
  ClutterActorBox content_box;
  clutter_actor_set_allocation (self, box, flags);

  theme_node = st_widget_get_theme_node (ST_WIDGET (self));
  st_theme_node_get_content_box (theme_node, box, &content_box);

  allocate ((CdosOverviewThumbnailsBox *)self, &content_box, flags);
}

static void
cdos_overview_thumbnails_box_get_preferred_width (ClutterActor *actor,
                                                  gfloat        for_height,
                                                  gfloat       *min_width_p,
                                                  gfloat       *natural_width_p)
{
  StThemeNode *theme_node = st_widget_get_theme_node (ST_WIDGET (actor));

  st_theme_node_adjust_for_height (theme_node, &for_height);

  getPreferredWidth ((CdosOverviewThumbnailsBox *)actor, &for_height, min_width_p, natural_width_p);

  st_theme_node_adjust_preferred_width (theme_node, min_width_p, natural_width_p);
}

static void
cdos_overview_thumbnails_box_get_preferred_height (ClutterActor *actor,
                                              gfloat        for_width,
                                              gfloat       *min_height_p,
                                              gfloat       *natural_height_p)
{
  StThemeNode *theme_node = st_widget_get_theme_node (ST_WIDGET (actor));

  st_theme_node_adjust_for_width (theme_node, &for_width);

  getPreferredHeight ((CdosOverviewThumbnailsBox *)actor, &for_width, min_height_p, natural_height_p);

  st_theme_node_adjust_preferred_height (theme_node, min_height_p, natural_height_p);
}

static void
cdos_overview_thumbnails_box_show (ClutterActor *actor)
{
    CdosOverviewThumbnailsBox *self = (gpointer)actor;
    CdosBaseWM *cdos_base_wm = cdos_global_get_window_manager (cdos_global_get ());
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);
    if (self->switchWorkspaceNotifyId)
    {
        CLUTTER_ACTOR_CLASS (cdos_overview_thumbnails_box_parent_class)->show (actor);
        return;
    }
    self->switchWorkspaceNotifyId = g_signal_connect (cdos_base_wm, "switch-workspace", G_CALLBACK (activeWorkspaceChanged), self);
    self->workspaceAddedId = g_signal_connect (wsm, "workspace-added", G_CALLBACK (onWorkspaceAdded), self);
    self->workspaceRemovedId = g_signal_connect (wsm, "workspace-removed", G_CALLBACK (onWorkspaceRemoved), self);

    CLUTTER_ACTOR_CLASS (cdos_overview_thumbnails_box_parent_class)->show (actor);
    addThumbnails (self, 0, meta_workspace_manager_get_n_workspaces (wsm));
}

/*
static void
cdos_overview_thumbnails_box_hide (ClutterActor *actor)
{
    CdosOverviewThumbnailsBox *self = (gpointer)actor;
    g_return_if_fail(CDOS_IS_OVERVIEW_THUMBNAILS_BOX(self));
    thumbnails_box_disconnect_signals (self);
    GList *iter;
    for (iter = self->thumbnails; iter; iter = iter->next)
    {
        CdosOverviewWorkspaceThumbnail *thumbnail = iter->data;
        //cdos_overview_workspace_thumbnail_destroy (thumbnail_index);
        clutter_actor_destroy ((ClutterActor *)thumbnail);
    }
    g_list_free(self->thumbnails);
    self->thumbnails = NULL;
    CLUTTER_ACTOR_CLASS (cdos_overview_thumbnails_box_parent_class)->hide (actor);
}
*/

gboolean
cdos_overview_thumbnails_box_key_press_event (CdosOverviewThumbnailsBox *self, ClutterEvent *event)
{
    ClutterModifierType modifiers = cdos_base_util_get_event_state (event);

    ClutterModifierType ctrlAltMask = CLUTTER_CONTROL_MASK | CLUTTER_MOD1_MASK;

    guint symbol = clutter_event_get_key_symbol (event);

    if (symbol == CLUTTER_KEY_Return || symbol == CLUTTER_KEY_space || symbol == CLUTTER_KEY_KP_Enter)
    {
        activateSelectedWorkspace (self);
        return TRUE;
    }

    if (modifiers & ctrlAltMask)
        return FALSE;

    return selectNextWorkspace (self, symbol);
}

static void
cdos_overview_thumbnails_box_class_init (CdosOverviewThumbnailsBoxClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS (klass);

    gobject_class->finalize = cdos_overview_thumbnails_box_finalize;
    gobject_class->dispose = cdos_overview_thumbnails_box_dispose;

    ClutterActorClass *parent_class = CLUTTER_ACTOR_CLASS (klass);

    parent_class->get_preferred_width = cdos_overview_thumbnails_box_get_preferred_width;
    parent_class->get_preferred_height = cdos_overview_thumbnails_box_get_preferred_height;
    parent_class->allocate = cdos_overview_thumbnails_box_allocate;
    parent_class->show = cdos_overview_thumbnails_box_show;
    //parent_class->hide = cdos_overview_thumbnails_box_hide;
    //parent_class->leave_event = cdos_overview_thumbnails_box_leave;
}

static void
cdos_overview_thumbnails_box_init (CdosOverviewThumbnailsBox *self)
{
    MetaDisplay *display = cdos_global_get_display (cdos_global_get());
    MetaWorkspaceManager *wsm = meta_display_get_workspace_manager (display);

    self->thumbnails = g_ptr_array_new ();

    // The "porthole" is the portion of the screen that we show in the workspaces
    self->porthole.x = 0;
    self->porthole.y = 0;
    meta_display_get_size (display, &self->porthole.width, &self->porthole.height);

    self->kb_thumbnail_index = meta_workspace_manager_get_active_workspace_index (wsm);
}

static void
cdos_overview_thumbnails_box_post_init (CdosOverviewThumbnailsBox *self)
{
    st_widget_add_style_class_name (ST_WIDGET (self), "workspace-thumbnails");
    clutter_actor_set_reactive ((ClutterActor *)self, TRUE);
    clutter_actor_set_request_mode ((ClutterActor *)self, CLUTTER_REQUEST_HEIGHT_FOR_WIDTH /* 横向排列工作区缩略图 */);

    g_signal_connect (self, "scroll-event", G_CALLBACK (onScrollEvent), self);

    self->add_workspace_box = CLUTTER_ACTOR (st_box_layout_new ());
    self->add_workspace_button = g_object_new (ST_TYPE_BUTTON,
        "style-class", "workspace-thumbnail-background", "can-focus", TRUE,
        "x-expand", TRUE, "y-expand", TRUE, NULL);
    ClutterActor *icon = g_object_new (ST_TYPE_ICON, "icon-name", "workspace-add-button", NULL);
    st_bin_set_child (ST_BIN (self->add_workspace_button), icon);
    clutter_actor_add_child (self->add_workspace_box, CLUTTER_ACTOR (self->add_workspace_button));
    clutter_actor_add_child (CLUTTER_ACTOR (self), self->add_workspace_box);
    g_signal_connect_object (self->add_workspace_button, "clicked", G_CALLBACK (request_new_workspace), self, 0);

    self->add_caption_box = CLUTTER_ACTOR (st_box_layout_new ());
    self->add_caption = g_object_new (ST_TYPE_LABEL, "text", _("New Workspace"),
        "x-expand", TRUE, "x-align", CLUTTER_ACTOR_ALIGN_CENTER, NULL);
    st_widget_add_style_class_name (ST_WIDGET (self->add_caption), "window-caption");
    clutter_actor_add_child (self->add_caption_box, CLUTTER_ACTOR (self->add_caption));
    clutter_actor_add_child (CLUTTER_ACTOR (self), self->add_caption_box);
}

CdosOverviewThumbnailsBox *
cdos_overview_thumbnails_box_new (void)
{
    CdosOverviewThumbnailsBox *instance = g_object_new (CDOS_TYPE_OVERVIEW_THUMBNAILS_BOX, NULL);

    cdos_overview_thumbnails_box_post_init (instance);

    return instance;
}
