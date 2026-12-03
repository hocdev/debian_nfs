#include <meta/window.h>
#include <meta/meta-cursor-tracker.h>
#include "cdos-window-overlay.h"
#include "cdos-window-clone.h"

#include "cdos-window-tracker.h"
#include "cdos-app.h"
#include "cdos-global.h"
#include "cdos-debug.h"

#include <math.h>

/**
 * SECTION: cdos-window-overlay
 * @Title: CdosWindowOverlay
 * @Short_description: 在 CdosWindowClone 上显示的 overlay
 *
 * 在 #CdosOverview 的 #CdosWindowClone 的窗口缩略图周围显示关闭按钮、图标及标题。
 */

#define WINDOWOVERLAY_ICON_SIZE 32
#define DEMANDS_ATTENTION_CLASS_NAME "window-list-item-demands-attention"

#define CLOSE_BUTTON_FADE_TIME 100


G_DEFINE_TYPE (CdosWindowOverlay, cdos_window_overlay, G_TYPE_OBJECT);

/* signal */
enum
{
    ACTIVATED, // activated
    SHOW_CLOSE_BUTTON, // show-close-button
    LAST_SIGNAL
};

static guint cdos_window_overlay_signals[LAST_SIGNAL] = {0};

static void cdos_window_overlay_close_window (ClutterActor *button, ClutterEvent *e, CdosWindowOverlay *self);

static void cdos_window_overlay_disconnect_window_added (CdosWindowOverlay *self);

static void cdos_window_overlay_disconnect_attention_signals (CdosWindowOverlay *self);

static void cdos_window_overlay_refresh_title (CdosWindowOverlay *self, const gchar *titleText);

static void
on_style_changed (StWidget *widget, gpointer user_data)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (user_data);

    clutter_actor_queue_relayout (self->parent_actor);
}

static void
on_notify_title (MetaWindow *window, GParamSpec *spec, gpointer user_data)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (user_data);

    cdos_window_overlay_refresh_title (self, meta_window_get_title (window));
}

static void
on_pointer_motion (ClutterActor *actor, ClutterEvent *event, gpointer user_data)
{
    CdosWindowOverlay *self = (CdosWindowOverlay *)user_data;
    if (!cdos_pointer_tracker_has_moved (self->pointer_tracker))
        return;

    // We might get motion events on the clone while the overlay is
    // hidden, e.g. during animations, we ignore these events,
    // as the close button will be shown as needed when the overlays
    // are shown again
    if (self->hidden)
        return;
    if (self->hovering)
        return;
    self->hovering = TRUE;
    cdos_window_overlay_show_close_button (self);
}

static gboolean
idleToggleCloseButton (CdosWindowOverlay *self)
{
    self->idle_toggle_close_id = 0ul;

    if (!clutter_actor_has_pointer ((ClutterActor *)self->window_clone)
        && !clutter_actor_has_pointer ((ClutterActor *)self->close_button))
        clutter_actor_hide ((ClutterActor *)self->close_button);

    return FALSE;
}

static void
idleHideCloseButton (CdosWindowOverlay *self)
{
    if (self->idle_toggle_close_id == 0ul)
        self->idle_toggle_close_id = g_timeout_add (750, (GSourceFunc) idleToggleCloseButton, self);
}

static gboolean
onPointerLeave (ClutterActor *gobject, ClutterEvent *event, gpointer user_data)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (user_data);

    // if (!cdos_pointer_tracker_has_moved (self->pointer_tracker) )
    //    return;

    self->hovering = FALSE;
    idleHideCloseButton (self);
    return FALSE;
}

static void
onDestroy (ClutterActor *gobject, gpointer user_data)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (user_data);
    g_signal_handlers_disconnect_by_data (self->window_clone, self);

    if (self->disconnectWindowAdded)
        self->disconnectWindowAdded (self);

    if (self->idle_toggle_close_id > 0)
    {
        g_source_remove (self->idle_toggle_close_id);
        self->idle_toggle_close_id = 0;
    }

    clutter_actor_destroy ((ClutterActor *)self->application_icon_box);
    clutter_actor_destroy ((ClutterActor *)self->close_button);
    clutter_actor_destroy ((ClutterActor *)self->title);

    self->disconnectAttentionSignals (self);

    g_signal_handler_disconnect (self->window_clone->meta_window, self->update_caption_id);

    g_free (self->pointer_tracker);
    g_object_unref (self);
}

static void
onWindowDemandsAttention (MetaDisplay *display, MetaWindow *meta_window, gpointer user_data)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (user_data);

    if (meta_window != self->window_clone->meta_window)
        return;

    if (!st_widget_has_style_class_name (ST_WIDGET (self->title), DEMANDS_ATTENTION_CLASS_NAME))
    {
        st_widget_add_style_class_name (ST_WIDGET (self->title), DEMANDS_ATTENTION_CLASS_NAME);
        st_widget_add_style_class_name (ST_WIDGET (self->application_icon_box), DEMANDS_ATTENTION_CLASS_NAME);
    }
}

static gboolean
onIdleFunc (gpointer user_data)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (user_data);

    g_signal_emit_by_name (self->window_clone, "activated");

    return FALSE;
}

static void
onWindowAdded (GObject *gobject, MetaWindow *win, gpointer user_data)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (user_data);

    if (self->disconnectWindowAdded)
        self->disconnectWindowAdded (self);

    if (meta_window_get_transient_for (win) == self->window_clone->meta_window)
    {
        // use an idle handler to avoid mapping problems -
        // see comment in Workspace._windowAdded
        self->idle_add_window = g_idle_add (onIdleFunc, self);
    }
}

static void
cdos_window_overlay_dispose (GObject *object)
{
    CdosWindowOverlay *self = CDOS_WINDOW_OVERLAY (object);
    if (self->idle_toggle_close_id)
    {
        g_source_remove (self->idle_toggle_close_id);
        self->idle_toggle_close_id = 0;
    }
    if (self->idle_add_window)
    {
        g_source_remove (self->idle_add_window);
        self->idle_add_window = 0;
    }
    G_OBJECT_CLASS (cdos_window_overlay_parent_class)->dispose (object);
}

static void
cdos_window_overlay_class_init (CdosWindowOverlayClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
    gobject_class->dispose = cdos_window_overlay_dispose;

    /**
     * CdosWindowOverlay::activated:
     * @overlay: #CdosWindowOverlay
     *
     *
     */
    cdos_window_overlay_signals[ACTIVATED] = g_signal_new ("activated",
                                                           G_TYPE_FROM_CLASS (klass),
                                                           G_SIGNAL_RUN_LAST,
                                                           0,
                                                           NULL,
                                                           NULL,
                                                           g_cclosure_marshal_VOID__VOID,
                                                           G_TYPE_NONE,
                                                           0);

    /**
     * CdosWindowOverlay::show-close-button:
     * @overlay: #CdosWindowOverlay
     *
     * 显示关闭按钮时发出该信号。
     *
     */
    cdos_window_overlay_signals[SHOW_CLOSE_BUTTON] = g_signal_new ("show-close-button",
                                                                   G_TYPE_FROM_CLASS (klass),
                                                                   G_SIGNAL_RUN_LAST,
                                                                   0,
                                                                   NULL,
                                                                   NULL,
                                                                   g_cclosure_marshal_VOID__VOID,
                                                                   G_TYPE_NONE,
                                                                   0);
}

static void
cdos_window_overlay_init (CdosWindowOverlay *self)
{
    self->title = NULL;
}

static void
cdos_window_overlay_post_init (CdosWindowOverlay *self, CdosWindowClone *window_clone, ClutterActor *parent_actor)
{
    MetaWindow *meta_window = window_clone->meta_window;
    MetaDisplay *display = cdos_global_get_display (cdos_global_get ());

    self->window_clone = window_clone;
    self->parent_actor = parent_actor;
    self->hidden = FALSE;
    self->hovering = FALSE;
    self->is_selected = FALSE;

    CdosWindowTracker *tracker = cdos_window_tracker_get_default ();
    CdosApp *app = cdos_window_tracker_get_window_app (tracker, meta_window);

    ClutterActor *icon = NULL;
    if (app)
        icon = cdos_app_create_icon_texture (app, WINDOWOVERLAY_ICON_SIZE);

    if (!icon)
    {
        icon = g_object_new (ST_TYPE_ICON,
                             "icon-name", "application-default-icon",
                             "icon-size", WINDOWOVERLAY_ICON_SIZE,
                             NULL);
    }

    self->icon = icon;

    self->application_icon_box = ST_BIN (st_bin_new ());
    st_widget_set_style_class_name ((StWidget *)self->application_icon_box, "window-iconbox");

    clutter_actor_set_opacity (CLUTTER_ACTOR (self->application_icon_box), 255);

    st_bin_set_child (self->application_icon_box, icon);
    clutter_actor_add_child (parent_actor, CLUTTER_ACTOR (self->application_icon_box));

    StButton *button = ST_BUTTON (st_button_new ());
    st_widget_set_style_class_name ((StWidget *)button, "window-close");
    self->close_button = button;

    clutter_actor_hide ((ClutterActor *)button);
    clutter_actor_add_child (parent_actor, (ClutterActor *)button);

    g_signal_connect (button, "clicked", G_CALLBACK (cdos_window_overlay_close_window), self);

    cdos_window_overlay_refresh_title (self, meta_window_get_title (meta_window));

    self->update_caption_id = g_signal_connect (meta_window, "notify::title", G_CALLBACK (on_notify_title), self);

    self->pointer_tracker = cdos_pointer_tracker_new ();

    g_signal_connect (window_clone, "motion-event", G_CALLBACK (on_pointer_motion), self);
    g_signal_connect (window_clone, "leave-event", G_CALLBACK (onPointerLeave), self);

    self->idle_toggle_close_id = 0;

    g_signal_connect (window_clone, "destroy", G_CALLBACK (onDestroy), self);

    self->attention_id =
        g_signal_connect (display, "window-demands-attention", G_CALLBACK (onWindowDemandsAttention), self);

    self->urgent_id = g_signal_connect (display, "window-marked-urgent", G_CALLBACK (onWindowDemandsAttention), self);

    self->disconnectAttentionSignals = cdos_window_overlay_disconnect_attention_signals;

    // force a style change if we are already on a stage - otherwise
    // the signal will be emitted normally when we are added
    if (clutter_actor_get_stage (parent_actor))
    {
        on_style_changed (NULL, self); // unknow
    }
}

/**
 * cdos_window_overlay_new:
 * @window_clone: 对 #CdosWindowClone 创建一个 #CdosWindowOverlay.
 * @parent_actor: #CdosWorkspaceMonitor 的 #windowOverlaysGroup (#ClutterActor).
 *
 * 创建一个 #CdosWindowOverlay.
 *
 * Returns: a #CdosWindowOverlay.
 */
CdosWindowOverlay *
cdos_window_overlay_new (CdosWindowClone *window_clone, ClutterActor *parent_actor)
{
    CdosWindowOverlay *instance = g_object_new (CDOS_TYPE_WINDOW_OVERLAY, NULL);

    cdos_window_overlay_post_init (instance, window_clone, parent_actor);

    return instance;
}

static void
cdos_window_overlay_refresh_title (CdosWindowOverlay *self, const gchar *titleText)
{
    const gchar *name = NULL;
    MetaWindow *mw;

    if (self->title)
    {
        name = clutter_actor_get_name (CLUTTER_ACTOR (self->title));
        st_label_set_text ((StLabel *)self->title, titleText);
    }
    else
    {
        self->title = st_label_new (titleText);
        clutter_actor_add_child (self->parent_actor, (ClutterActor *)self->title);
    }
    // StWidget *title = st_label_new ( titleText );
    st_widget_set_style_class_name (self->title, "window-caption");

    clutter_actor_set_name (CLUTTER_ACTOR (self->title), name);

    clutter_text_set_ellipsize ((ClutterText *)st_label_get_clutter_text ((StLabel *)self->title), PANGO_ELLIPSIZE_END);

    mw = self->window_clone->meta_window;

    if (meta_window_is_above (mw))
    {
        st_widget_add_style_class_name (self->title, DEMANDS_ATTENTION_CLASS_NAME);
        st_widget_add_style_class_name (ST_WIDGET (self->application_icon_box), DEMANDS_ATTENTION_CLASS_NAME);
    }

    g_signal_connect (self->title, "style-changed", G_CALLBACK (on_style_changed), self);

    if (clutter_actor_get_stage (self->parent_actor))
        on_style_changed (self->title, self);
}

/**
 * cdos_window_overlay_set_selected:
 * @self: #CdosWindowOverlay
 * @selected: 是否被选中。
 *
 * 如果 #CdosWindowClone 被选中，则设置与它对应的 #CdosWindowOverlay 的 selected 为 %TRUE.
 */
void
cdos_window_overlay_set_selected (CdosWindowOverlay *self, gboolean selected)
{
    if (self->is_selected == selected)
        return;

    self->is_selected = selected;

    // g_strdup ( clutter_actor_get_name ( CLUTTER_ACTOR(self->title) ) );

    if (selected)
        clutter_actor_set_name (CLUTTER_ACTOR (self->title), "selected");
    else
        clutter_actor_set_name (CLUTTER_ACTOR (self->title), "");

    cdos_window_overlay_refresh_title (self, st_label_get_text ((StLabel *)self->title));

    if (selected)
        cdos_window_overlay_show_close_button (self);
    else
        cdos_window_overlay_hide_close_button (self);
}

/**
 * cdos_window_overlay_hide:
 * @clone: #CdosWindowClone.
 * @self: #CdosWindowOverlay.
 *
 * 隐藏 #CdosWindowClone 的 #CdosWindowOverlay.
 */
void
cdos_window_overlay_hide (CdosWindowClone *clone, CdosWindowOverlay *self)
{
    self->hidden = TRUE;
    clutter_actor_hide ((ClutterActor *)self->close_button);
    clutter_actor_hide ((ClutterActor *)self->title);
    clutter_actor_hide ((ClutterActor *)self->application_icon_box);
}

/**
 * cdos_window_overlay_show:
 * @clone: #CdosWindowClone.
 * @self: #CdosWindowOverlay.
 *
 * 显示 #CdosWindowClone 的 #CdosWindowOverlay.
 */
void
cdos_window_overlay_show (CdosWindowClone *clone, CdosWindowOverlay *self)
{
    self->hidden = FALSE;
    self->hovering = FALSE;
    clutter_actor_show ((ClutterActor *)self->title);
    clutter_actor_show ((ClutterActor *)self->application_icon_box);
}

/* *
 * cdos_window_overlay_fadein:
 * @self: #CdosWindowOverlay.
 *
 * #CdosWindowOverlay 渐入。
 */
void
cdos_window_overlay_fadein (CdosWindowOverlay *self)
{
    cdos_window_overlay_show (NULL, self);
    /*
    ClutterActor *title = (ClutterActor *)self->title;
    clutter_actor_set_opacity (title, 0);

    ClutterActor *parent = clutter_actor_get_parent (self->parent_actor);
    clutter_actor_set_child_above_sibling (parent, self->parent_actor, NULL);
    cdos_transition_simple (title, CLUTTER_EASE_OUT_QUAD, CLOSE_BUTTON_FADE_TIME, "opacity", 255, NULL);
    cdos_transition_simple ((ClutterActor *)self->application_icon_box,
                            CLUTTER_EASE_OUT_QUAD,
                            CLOSE_BUTTON_FADE_TIME,
                            "opacity", 255, NULL);
    */
}


gfloat
cdos_window_overlay_chrome_width (CdosWindowOverlay *self)
{
    return clutter_actor_get_width (CLUTTER_ACTOR (self->close_button));
}


void
cdos_window_overlay_chrome_heights (CdosWindowOverlay *self, gfloat *h_overlap, gfloat *h_space)
{
    *h_overlap = clutter_actor_get_height ((ClutterActor *)self->close_button);
    *h_space = clutter_actor_get_height ((ClutterActor *)self->application_icon_box);
}

static void
cdos_window_overlay_update_icon_caption_width (CdosWindowOverlay *self,
                                               gfloat clone_x,
                                               gfloat clone_y,
                                               gfloat cloneWidth,
                                               gfloat cloneHeight,
                                               gfloat maxWidth)
{
    ClutterActor *title = (ClutterActor *)self->title;
    StBin *icon;
    gfloat title_x, title_y;
    gfloat icon_x, icon_y;
    gfloat icon_width, icon_height, title_height;

    icon_width = clutter_actor_get_width ((ClutterActor *)self->application_icon_box);
    icon_height = clutter_actor_get_width ((ClutterActor *)self->application_icon_box);
    title_height = clutter_actor_get_height (title);

    gfloat twidth = fmin (maxWidth - icon_width, clutter_actor_get_width (title));
    clutter_actor_set_width (title, twidth);

    title_x = clone_x + (icon_width + cloneWidth - twidth) / 2;

    title_y = clone_y + cloneHeight + icon_height / 2 - title_height / 2;

    clutter_actor_set_position (title, title_x, title_y);

    icon = self->application_icon_box;

    icon_x = title_x - icon_width;
    icon_y = clone_y + cloneHeight;

    clutter_actor_set_position ((ClutterActor *)icon, icon_x, icon_y);
}

/**
 * cdos_window_overlay_update_positions:
 * @self: #CdosWindowOverlay.
 * @clone_x: #CdosWindowClone 的 x
 * @clone_y: #CdosWindowClone 的 y
 * @cloneWidth: #CdosWindowClone 的 width
 * @cloneHeight: #CdosWindowClone 的 height
 * @maxWidth: 最大宽度。
 *
 * 设置 #CdosWindowOverlay 的位置。
 */
void
cdos_window_overlay_update_positions (CdosWindowOverlay *self,
                                      gfloat clone_x,
                                      gfloat clone_y,
                                      gfloat clone_width,
                                      gfloat clone_height,
                                      gfloat max_width)
{
    ClutterActor *button = (ClutterActor *)self->close_button;
    StSide side = ST_SIDE_RIGHT;
    gfloat button_x, button_y;
    gfloat button_w, button_h;
    clutter_actor_get_size (button, &button_w, &button_h);
    button_y = clone_y - button_h / 2;

    if (side == ST_SIDE_LEFT)
        button_x = clone_x - button_w / 2;
    else
        button_x = clone_x + clone_width - button_w / 2;

    clutter_actor_set_position ((ClutterActor *)button, button_x, button_y);

    cdos_window_overlay_update_icon_caption_width (self, clone_x, clone_y, clone_width, clone_height, max_width);
}


static void
cdos_window_overlay_close_window (ClutterActor *button, ClutterEvent *e, CdosWindowOverlay *self)
{
    MetaWindow *meta_window = self->window_clone->meta_window;
    MetaWorkspace *workspace = meta_window_get_workspace (meta_window);
    // gint window_added_id;

    if (self->disconnectWindowAdded)
    {
        self->disconnectWindowAdded (self);
    }

    self->window_added_id = g_signal_connect (workspace, "window-added", G_CALLBACK (onWindowAdded), self);

    self->disconnectWindowAdded = cdos_window_overlay_disconnect_window_added;

    meta_window_delete (meta_window, cdos_global_get_current_time (cdos_global_get ()));
}

/**
 * cdos_window_overlay_show_close_button:
 * @self: #CdosWindowOverlay.
 *
 * 显示 #CdosWindowOverlay 的关闭按钮。
 */
void
cdos_window_overlay_show_close_button (CdosWindowOverlay *self)
{
    if (self->idle_toggle_close_id > 0)
    {
        g_source_remove (self->idle_toggle_close_id);
        self->idle_toggle_close_id = 0;
    }
    ClutterActor *parent = clutter_actor_get_parent (self->parent_actor);
    clutter_actor_set_child_above_sibling (parent, self->parent_actor, NULL);

    clutter_actor_show ((ClutterActor *)self->close_button);
    g_signal_emit (self, cdos_window_overlay_signals[SHOW_CLOSE_BUTTON], 0);
}

/**
 * cdos_window_overlay_hide_close_button:
 * @self: #CdosWindowOverlay.
 *
 * 隐藏 #CdosWindowOverlay 的关闭按钮。
 */
void
cdos_window_overlay_hide_close_button (CdosWindowOverlay *self)
{
    if (self->idle_toggle_close_id > 0)
    {
        g_source_remove (self->idle_toggle_close_id);
        self->idle_toggle_close_id = 0;
    }
    clutter_actor_hide (CLUTTER_ACTOR (self->close_button));
    self->hovering = FALSE;
}


static void
cdos_window_overlay_disconnect_attention_signals (CdosWindowOverlay *self)
{
    MetaDisplay *display = cdos_global_get_display (cdos_global_get ());

    g_signal_handler_disconnect (display, self->attention_id);
    g_signal_handler_disconnect (display, self->urgent_id);
}

static void
cdos_window_overlay_disconnect_window_added (CdosWindowOverlay *self)
{
    MetaWindow *meta_window = self->window_clone->meta_window;
    MetaWorkspace *workspace = meta_window_get_workspace (meta_window);

    g_signal_handler_disconnect (workspace, self->window_added_id);

    self->disconnectWindowAdded = NULL;
}

/**
 * cdos_pointer_tracker_new:
 *
 * 记录光标位置，用于判断两次光标位置是否相同。
 *
 * Returns: a #CdosPointerTracker
 */
CdosPointerTracker *
cdos_pointer_tracker_new (void)
{
    CdosPointerTracker *self = g_new0 (CdosPointerTracker, 1);
    MetaDisplay *display = cdos_global_get_display (cdos_global_get ());
    self->pointer = meta_cursor_tracker_get_for_display (display);
    meta_cursor_tracker_get_pointer (self->pointer, &self->lastPointerX, &self->lastPointerY, NULL);
    return self;
}

/**
 * cdos_pointer_tracker_has_moved:
 * @self: #CdosPointerTracker
 *
 * 判断光标相对上次位置是否已经移动
 *
 * Returns: %TRUE / %FALSE
 *
 */
gboolean
cdos_pointer_tracker_has_moved (CdosPointerTracker *self)
{
    gint pointerX, pointerY;
    gboolean has_moved = FALSE;

    meta_cursor_tracker_get_pointer (self->pointer, &pointerX, &pointerY, NULL);

    if (pointerX != self->lastPointerX || pointerY != self->lastPointerY)
        has_moved = TRUE;

    self->lastPointerX = pointerX;
    self->lastPointerY = pointerY;

    return has_moved;
}
