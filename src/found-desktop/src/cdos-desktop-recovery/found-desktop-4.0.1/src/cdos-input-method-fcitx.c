#include "config.h"

#include <gio/gio.h>
#include <meta/util.h>
#include <unistd.h>

#include "cdos-input-method.h"

#define FCITX_METHOD "org.fcitx.Fcitx.InputMethod"
#define FCITX_CONTEXT "org.fcitx.Fcitx.InputContext"

typedef struct _CdosInputMethodFcitx
{
    ClutterInputMethod parent_instance;
    ClutterInputContentHintFlags hints;
    ClutterInputContentPurpose purpose;
    ClutterInputFocus *focus;
    gchar *preedit;
    GDBusConnection *connection;
    gchar *path;
    gchar *owner;
    gchar *service;
    GCancellable *context_request;
    guint watch_id;
    guint signal_id;
} CdosInputMethodFcitx;

typedef struct _CdosInputMethodFcitxClass
{
    ClutterInputMethodClass parent_class;
} CdosInputMethodFcitxClass;

typedef struct
{
    CdosInputMethodFcitx *self;
    GCancellable *cancellable;
} ContextRequest;

typedef struct
{
    CdosInputMethodFcitx *self;
    ClutterInputFocus *focus;
    ClutterEvent *event;
} PendingKey;

G_DEFINE_TYPE (CdosInputMethodFcitx, cdos_input_method_fcitx, CLUTTER_TYPE_INPUT_METHOD)
G_STATIC_ASSERT (sizeof (CdosInputMethodFcitx) == 96);

enum { FOCUS_IN, FOCUS_OUT, RESET, N_SIGNALS };
static guint signals[N_SIGNALS];

static gboolean
private_input (CdosInputMethodFcitx *self)
{
    return self->purpose == CLUTTER_INPUT_CONTENT_PURPOSE_PASSWORD ||
           (self->hints & CLUTTER_INPUT_CONTENT_HINT_SENSITIVE_DATA) != 0;
}

static void
context_call (CdosInputMethodFcitx *self, const gchar *method, GVariant *parameters)
{
    if (self->path)
        g_dbus_connection_call (self->connection, self->owner, self->path, FCITX_CONTEXT,
                                method, parameters, NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    else if (parameters)
        g_variant_unref (g_variant_ref_sink (parameters));
}

static void
context_signal (GDBusConnection *connection, const gchar *sender, const gchar *path,
                const gchar *interface, const gchar *signal, GVariant *data, gpointer user_data)
{
    CdosInputMethodFcitx *self = user_data;
    ClutterInputMethod *im = CLUTTER_INPUT_METHOD (self);

    if (!self->focus || private_input (self))
        return;

    if (g_str_equal (signal, "CommitString") && g_variant_is_of_type (data, G_VARIANT_TYPE ("(s)")))
    {
        const gchar *text;
        g_variant_get (data, "(&s)", &text);
        clutter_input_method_commit (im, text);
    }
    else if (g_str_equal (signal, "ForwardKey") && g_variant_is_of_type (data, G_VARIANT_TYPE ("(uui)")))
    {
        guint keyval, state;
        gint release;
        g_variant_get (data, "(uui)", &keyval, &state, &release);
        clutter_input_method_forward_key (im, keyval, 0, state, CLUTTER_CURRENT_TIME, !release);
    }
    else if (g_str_equal (signal, "DeleteSurroundingText") && g_variant_is_of_type (data, G_VARIANT_TYPE ("(iu)")))
    {
        gint offset;
        guint length;
        g_variant_get (data, "(iu)", &offset, &length);
        clutter_input_method_delete_surrounding (im, offset, length);
    }
    else if (g_str_equal (signal, "UpdateFormattedPreedit") && g_variant_is_of_type (data, G_VARIANT_TYPE ("(a(si)i)")))
    {
        GVariantIter *parts;
        gint cursor, style;
        const gchar *text;
        GString *preedit = g_string_new (NULL);
        g_variant_get (data, "(a(si)i)", &parts, &cursor);
        while (g_variant_iter_next (parts, "(&si)", &text, &style))
            g_string_append (preedit, text);
        g_variant_iter_free (parts);
        guint position = g_utf8_strlen (preedit->str, CLAMP (cursor, 0, (gint) preedit->len));

        g_free (self->preedit);
        self->preedit = g_string_free (preedit, FALSE);
        clutter_input_method_set_preedit_text (im, self->preedit, position);
    }
}

static void
clear_context (CdosInputMethodFcitx *self)
{
    if (self->context_request)
        g_cancellable_cancel (self->context_request);
    g_clear_object (&self->context_request);
    if (self->signal_id)
    {
        g_dbus_connection_signal_unsubscribe (self->connection, self->signal_id);
        self->signal_id = 0;
    }
    context_call (self, "DestroyIC", NULL);
    g_clear_pointer (&self->path, g_free);
    g_clear_pointer (&self->owner, g_free);
    g_clear_object (&self->connection);
}

static void
context_created (GObject *source, GAsyncResult *result, gpointer data)
{
    ContextRequest *request = data;
    CdosInputMethodFcitx *self = request->self;
    g_autoptr(GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, NULL);

    if (reply && request->cancellable == self->context_request)
    {
        gint id;
        g_autoptr(GVariant) identifier = g_variant_get_child_value (reply, 0);
        id = g_variant_get_int32 (identifier);
        if (id >= 0)
        {
            self->path = g_strdup_printf ("/inputcontext_%d", id);
            self->signal_id = g_dbus_connection_signal_subscribe (self->connection, self->owner,
                FCITX_CONTEXT, NULL, self->path, NULL, G_DBUS_SIGNAL_FLAGS_NONE, context_signal, self, NULL);
            context_call (self, "SetCapacity", g_variant_new ("(u)", 8u));
            if (self->focus && !private_input (self))
                context_call (self, "FocusIn", NULL);
        }
    }
    g_object_unref (self);
    g_object_unref (request->cancellable);
    g_free (request);
}

static void
fcitx_appeared (GDBusConnection *connection, const gchar *service, const gchar *owner, gpointer data)
{
    CdosInputMethodFcitx *self = data;
    clear_context (self);
    self->connection = g_object_ref (connection);
    self->owner = g_strdup (owner);
    self->context_request = g_cancellable_new ();
    ContextRequest *request = g_new (ContextRequest, 1);
    request->self = g_object_ref (self);
    request->cancellable = g_object_ref (self->context_request);
    g_dbus_connection_call (connection, owner, "/inputmethod", FCITX_METHOD, "CreateICv3",
                            g_variant_new ("(si)", "found-desktop", (gint) getpid ()),
                            G_VARIANT_TYPE ("(ibuuuu)"), G_DBUS_CALL_FLAGS_NONE, -1, self->context_request,
                            context_created, request);
}

static void
fcitx_vanished (GDBusConnection *connection, const gchar *service, gpointer data)
{
    clear_context (data);
}

static void
focus_in (ClutterInputMethod *im, ClutterInputFocus *focus)
{
    CdosInputMethodFcitx *self = (CdosInputMethodFcitx *) im;
    self->focus = focus;
    if (!private_input (self))
        context_call (self, "FocusIn", NULL);
    g_signal_emit (im, signals[FOCUS_IN], 0);
}

static void
focus_out (ClutterInputMethod *im)
{
    CdosInputMethodFcitx *self = (CdosInputMethodFcitx *) im;
    self->focus = NULL;
    context_call (self, "FocusOut", NULL);
    if (self->preedit)
    {
        g_clear_pointer (&self->preedit, g_free);
        clutter_input_method_set_preedit_text (im, NULL, 0);
    }
    g_signal_emit (im, signals[FOCUS_OUT], 0);
}

static void
reset (ClutterInputMethod *im)
{
    context_call ((CdosInputMethodFcitx *) im, "Reset", NULL);
    g_signal_emit (im, signals[RESET], 0);
}

static void
set_cursor_location (ClutterInputMethod *im, const graphene_rect_t *rect)
{
    context_call ((CdosInputMethodFcitx *) im, "SetCursorRect",
                  g_variant_new ("(iiii)", (gint) graphene_rect_get_x (rect),
                    (gint) graphene_rect_get_y (rect), (gint) graphene_rect_get_width (rect),
                    (gint) graphene_rect_get_height (rect)));
    g_signal_emit_by_name (im, "cursor-location-changed", rect);
}

static void
set_surrounding (ClutterInputMethod *im, const gchar *text, guint cursor, guint anchor)
{
    CdosInputMethodFcitx *self = (CdosInputMethodFcitx *) im;
    if (private_input (self))
        return;

    if (text)
        context_call (self, "SetSurroundingText", g_variant_new ("(suu)", text, cursor, anchor));
    else
        context_call (self, "SetSurroundingTextPosition", g_variant_new ("(uu)", cursor, anchor));
}

static void
update_hints (ClutterInputMethod *im, ClutterInputContentHintFlags hints)
{
    ((CdosInputMethodFcitx *) im)->hints = hints;
}

static void
update_purpose (ClutterInputMethod *im, ClutterInputContentPurpose purpose)
{
    CdosInputMethodFcitx *self = (CdosInputMethodFcitx *) im;
    self->purpose = purpose;
    context_call (self, "SetCapacity", g_variant_new ("(u)", 8u));
}

static void
key_processed (GObject *source, GAsyncResult *result, gpointer data)
{
    PendingKey *key = data;
    gint filtered = 0;
    g_autoptr(GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, NULL);
    if (reply)
        g_variant_get (reply, "(i)", &filtered);
    if (key->focus == key->self->focus)
        clutter_input_method_notify_key_event (CLUTTER_INPUT_METHOD (key->self), key->event, filtered > 0);

    clutter_event_free (key->event);
    g_object_unref (key->self);
    g_free (key);
}

static gboolean
filter_key (ClutterInputMethod *im, const ClutterEvent *event)
{
    CdosInputMethodFcitx *self = (CdosInputMethodFcitx *) im;
    ClutterEventType type = clutter_event_type (event);
    if (!self->path || !self->focus || private_input (self) ||
        (type != CLUTTER_KEY_PRESS && type != CLUTTER_KEY_RELEASE))
        return FALSE;

    ClutterModifierType state = clutter_event_get_state (event);
    guint modifiers = state & (CLUTTER_SHIFT_MASK | CLUTTER_LOCK_MASK | CLUTTER_CONTROL_MASK);
    if (state & CLUTTER_SUPER_MASK)
        modifiers |= 1u << 6;
    if (state & CLUTTER_META_MASK)
        modifiers |= CLUTTER_META_MASK;

    PendingKey *key = g_new (PendingKey, 1);
    key->self = g_object_ref (self);
    key->focus = self->focus;
    key->event = clutter_event_copy (event);
    g_dbus_connection_call (self->connection, self->owner, self->path, FCITX_CONTEXT, "ProcessKeyEvent",
        g_variant_new ("(uuuiu)", clutter_event_get_key_symbol (event),
                       (guint) clutter_event_get_key_code (event), modifiers,
                       type == CLUTTER_KEY_RELEASE, clutter_event_get_time (event)),
        G_VARIANT_TYPE ("(i)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL, key_processed, key);
    return TRUE;
}

static void
cdos_input_method_fcitx_dispose (GObject *object)
{
    CdosInputMethodFcitx *self = (CdosInputMethodFcitx *) object;
    g_clear_handle_id (&self->watch_id, g_bus_unwatch_name);
    clear_context (self);
    g_clear_pointer (&self->preedit, g_free);
    g_clear_pointer (&self->service, g_free);
    G_OBJECT_CLASS (cdos_input_method_fcitx_parent_class)->dispose (object);
}

static void
cdos_input_method_fcitx_class_init (CdosInputMethodFcitxClass *klass)
{
    G_OBJECT_CLASS (klass)->dispose = cdos_input_method_fcitx_dispose;
    ClutterInputMethodClass *im = CLUTTER_INPUT_METHOD_CLASS (klass);
    im->focus_in = focus_in;
    im->focus_out = focus_out;
    im->reset = reset;
    im->set_cursor_location = set_cursor_location;
    im->set_surrounding = set_surrounding;
    im->update_content_hints = update_hints;
    im->update_content_purpose = update_purpose;
    im->filter_key_event = filter_key;

    const gchar *names[] = { "focus-in", "focus-out", "reset" };
    for (guint i = 0; i < G_N_ELEMENTS (names); i++)
        signals[i] = g_signal_new (names[i], G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                   0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
cdos_input_method_fcitx_init (CdosInputMethodFcitx *self)
{
    const gchar *display = g_getenv ("DISPLAY");
    const gchar *separator = display ? strrchr (display, ':') : NULL;
    if (meta_is_wayland_compositor () || !separator || !g_ascii_isdigit (separator[1]))
        return;

    self->service = g_strdup_printf ("org.fcitx.Fcitx-%d", (gint) g_ascii_strtoll (separator + 1, NULL, 10));
    self->watch_id = g_bus_watch_name (G_BUS_TYPE_SESSION, self->service, G_BUS_NAME_WATCHER_FLAGS_NONE,
                                     fcitx_appeared, fcitx_vanished, self, NULL);
}

ClutterInputMethod *
cdos_input_method_fcitx_new (void)
{
    return g_object_new (cdos_input_method_fcitx_get_type (), NULL);
}
