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
/*
 *      CdosScreenSaver                 CdosUserVerifier
 *      -----> BeginVerification      ----->.
 *                                          |
 *              <------------------发送AskSecretQuery信号，循环等待
 *        --->AnswerQuery返回密码   --->  验证
 **/

#include <time.h>
#include <stddef.h>
#include <langinfo.h>
#include <fcntl.h>

#include <meta/boxes.h>
//#include <meta/meta-blur-effect.h>
#include <meta/meta-cursor-tracker.h>
#include <meta/meta-idle-monitor.h>
#include <meta/meta-x11-display.h>

#include <act/act.h>

#include "cdos-global.h"
#include "cdos-background.h"
#include "cdos-layout-manager.h"
#include "cdos-session.h"
#include "cdos-start.h"
#include "cdos-popup-menu.h"
#include "cdos-popup-menu-manager.h"

#include "cdos-screen-saver.h"
#include "cdos-message-dialog.h"
#include "cdos-message-tray.h"
#include "cdos-login-manager.h"
#include "cdos-util.h"
#include <grp.h>

#define MAX_RETRIES 5   /* 最大尝试次数 */
#define FPRINT_MAX_RETRIES 3
#define ADD_LOCK_TIME 15 /*超过错误次数后每次错误增加时间*/
#define LOCK_TIME 60  /* 超过错误次数后等待时间 */

typedef enum
{
    VERIFY_BEGIN = 1,
    ANSWER_QUERY,
    VERIFYING,
    VERIFY_END
}VerifyState;

typedef enum
{
    CS_HIDE,
    CS_HIDING,
    CS_SHOWING,
    CS_SHOWN,
}ContentsState;

typedef enum
{
    SCREEN_REQUEST_LOCK,
    SCREEN_REQUEST_PROTECTION,
    SCREEN_REQUEST_NONE
} ScreenRequest;

enum
{
    ACTIVE_CHANGED,
    PROTECT_ACTIVE_CHANGED,
    LAST_SIGNAL
};

typedef enum
{
    UNLOCK_ACCEPTED = 0,
    UNLOCK_ALREADY_INACTIVE = 1,
    UNLOCK_EMPTY_PASSWORD = 2,
    UNLOCK_UNAVAILABLE = 3
} UnlockResult;

static guint signals[LAST_SIGNAL] = {0};

struct _CdosScreenSaver
{
    StWidget parent_instance;

    gboolean is_active;
    gboolean is_modal;
    VerifyState state;
    ContentsState contents_state;

    GPid child_pid;
    guint watch_id;
    GDBusNodeInfo *dbus_node_info;
    CdosSessionPresence *presence;
    GDBusConnection *connection;
    GDBusConnection *system_connection;
    GDBusProxy *proxy;
    GDBusProxy *fp_proxy;
    GDBusProxy *session_proxy;

    GSettings *settings;

    ActUser *user;

    gchar *service;
    gchar *username;
    gchar *cached_password;
    guint  retry_count;
    guint over_retry;

    GDBusProxy *account_locktime;

    gchar *cached_clipboard;

    CdosGlobal *global;
    ClutterActor *stage;
    int monitor;

    CdosLayoutManager *layout;
    CdosMessageTray *message_tray;

    ClutterEffect *effect;
    ClutterActor *background;
    CdosBackgroundManager *background_manager;
    ClutterActor *mask_actor;

    ClutterActor *contents;
    ClutterActor *arrow;
    ClutterActor *user_icon;
    ClutterActor *username_label;
    ClutterActor *prompt_entry;
    ClutterActor *prompt_label;
    ClutterActor *text_info_label;
    ClutterActor *message_label;
    ClutterActor *switch_user_button;
    ClutterActor *unlock_button;
    ClutterActor *power_button;
    ClutterActor *button_box;
    StWidget     *entry_primary_icon;

    CdosPopupMenu *menu;
    CdosMessageDialog *dialog;

    ClutterActor *time_label;
    ClutterActor *date_label;
    ClutterActor *lunar_label;
    ClutterActor *motto_label;
    ClutterActor *calendar;

    gulong monitors_changed_id;
    gulong time_update_id;
    gulong user_changed_id;
    gulong source_added_id;

    struct timespec last_locked_time;
    guint prompt_lock_id;

    MetaIdleMonitor *idle_monitor;
    guint idle_watch_id;
    guint active_watch_id;
    guint timeout_hide_id;

    gboolean skip_unlock;
    gboolean verify_success;

    gint fprint_status;
    gboolean auto_unlock;

    ClutterActor *protection_overlay;
    gint64 active_since;
    guint bus_owner_id;
    guint bus_registration_id;
    gulong protection_event_id;
    ScreenRequest screen_request;
    gboolean protect_active;

    /* Reserved instance storage for the 4.0.5 ABI. */
    guint8 reserved_405[208];
};

G_STATIC_ASSERT (offsetof (CdosScreenSaver, is_active) == 0x28);
G_STATIC_ASSERT (offsetof (CdosScreenSaver, protect_active) == 0x224);
G_STATIC_ASSERT (sizeof (CdosScreenSaver) == 760);

G_DEFINE_TYPE (CdosScreenSaver, cdos_screen_saver, ST_TYPE_WIDGET);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (CdosScreenSaver, g_object_unref)

static CdosScreenSaver *global_screensaver = NULL;

/* cdos-session 需要用到GetActive, ActiveChanged */

//"            <arg type=\"u\" name=\"return_id\" direction=\"out\" />"

#define SCREESAVER_DBUS_NAME    "org.freedesktop.ScreenSaver"
#define SCREESAVER_PATH         "/org/freedesktop/ScreenSaver"
#define SCREESAVER_INTERFACE    "org.freedesktop.ScreenSaver"

#define SCREEN_LOCK_NAME    "com.nfs.securitycenter"
#define SCREEN_LOCK_PATH    "/SecuritySetting/accountsetting"
#define SCREEN_LOCK_INTERFACE   "com.nfs.securitycenter.accountsettinginterface"

static const char *screensaver_dbus_xml =
"<node name=\"/org/freedesktop/ScreenSaver\">"
"    <interface name=\"org.freedesktop.ScreenSaver\">"
"        <method name=\"Lock\">"
"        </method>"
"        <method name=\"Unlock\">"
"            <arg type=\"s\" name=\"password\" direction=\"in\" />"
"            <arg type=\"i\" name=\"result\" direction=\"out\" />"
"        </method>"
"        <method name=\"UnlockReady\">"
"            <arg type=\"b\" name=\"result\" direction=\"out\" />"
"        </method>"
"        <method name=\"GetActive\">"
"            <arg type=\"b\" name=\"active\" direction=\"out\" />"
"        </method>"
"        <method name=\"SetActive\">"
"            <arg type=\"b\" name=\"value\" direction=\"in\" />"
"        </method>"
"        <method name=\"GetActiveTime\">"
"            <arg type=\"u\" name=\"value\" direction=\"out\" />"
"        </method>"
"        <method name=\"ProtectScreen\"/>"
"        <method name=\"GetProtectActive\">"
"            <arg type=\"b\" name=\"active\" direction=\"out\" />"
"        </method>"
"        <signal name=\"ProtectActiveChanged\">"
"            <arg type=\"b\" name=\"new_value\" />"
"        </signal>"
"        <signal name=\"ActiveChanged\">"
"            <arg type=\"b\" name=\"new_value\" />"
"        </signal>"
"        <signal name=\"WakeUpScreen\" />"
"    </interface>"
"</node>";

static void handle_method_call (GDBusConnection *connection G_GNUC_UNUSED,
                                const gchar *sender,
                                const gchar *object_path G_GNUC_UNUSED,
                                const gchar *interface,
                                const gchar *method,
                                GVariant    *parameters,
                                GDBusMethodInvocation *invocation,
                                CdosScreenSaver *self);

static void active_changed (CdosScreenSaver *self, gboolean active);
static void protect_active_changed (CdosScreenSaver *self, gboolean active);
static void disarm_protection_events (CdosScreenSaver *self);
static void verification_complete (CdosScreenSaver *self);
static void verification_failed (CdosScreenSaver *self);
static void answer_query (CdosScreenSaver *self);
static void show_password_prompt (CdosScreenSaver *self);

static void show_calendar (CdosScreenSaver *self, gboolean animate);
static void hide_calendar (CdosScreenSaver *self);

static void on_cancel_clicked (StButton *btn,
                               gint      button,
                               CdosScreenSaver *self);

static gboolean user_in_nopasswdlogin_group(const char *name);


static const GDBusInterfaceVTable interface_vtable =
{
    (GDBusInterfaceMethodCallFunc)handle_method_call,
    NULL,
    NULL,
};

static gboolean
is_fingerprint_only (void)
{
    gchar buf[1] = {0};
    const gchar *protect_level = "/etc/userinfo/ProtectLevel";
    const gchar *user_verify_type = "/etc/userinfo/UserVerifyType";
    /*
    if (!g_file_test (protect_level, G_FILE_TEST_EXISTS) ||
        !g_file_test (user_verify_type, G_FILE_TEST_EXISTS))
        return FALSE;
    */

    int fd;
    fd = open (protect_level, O_RDONLY);
    if (fd == -1)
        return FALSE;
    if (read (fd, buf, 1) == -1)
    {
        close (fd);
        return FALSE;
    }
    close (fd);
    if (buf[0] == '1')
    {
        return TRUE;
    }

    fd = open (user_verify_type, O_RDONLY);
    if (fd == -1)
        return FALSE;
    if (read (fd, buf, 1) == -1)
    {
        close (fd);
        return FALSE;
    }
    close (fd);
    if (buf[0] == '2')
    {
        return TRUE;
    }
    return FALSE;
}

static gint 
dbus_get_account_lock_info (CdosScreenSaver *self, const gchar *method_name)
{
    gint result = -1;
    GVariant *variant;
    if (self->account_locktime) 
    {
        variant = g_dbus_proxy_call_sync (self->account_locktime,
                                        method_name,
                                        NULL,
                                        G_DBUS_CALL_FLAGS_NONE,
                                        -1,
                                        NULL,
                                        NULL);
        if (variant)
        {
            g_variant_get (variant, "(i)", &result);
            g_variant_unref (variant);
        }
    }
    return result;
}

static gboolean
change_message (CdosScreenSaver *self)
{
    struct timespec ts;
    clock_gettime (CLOCK_REALTIME, &ts);
    time_t elapsed = ts.tv_sec - self->last_locked_time.tv_sec;
    int account_time, interval_time;
    account_time = dbus_get_account_lock_info (self, "getAccountLockTime");
    if (account_time < 0)
        account_time = LOCK_TIME;
    
    interval_time = dbus_get_account_lock_info (self, "getIntervalTime");
    if (interval_time < 0)
        interval_time = ADD_LOCK_TIME;

    int real_lock_time = (self->over_retry - 1) * interval_time + account_time;
    if (elapsed >= real_lock_time)
    {
        self->prompt_lock_id = 0;
        clutter_actor_set_reactive (self->prompt_entry, TRUE);
        st_label_set_text ((StLabel *)self->message_label, "");
        return FALSE;
    }
    else
    {
        char *msg;
        elapsed = real_lock_time - elapsed;
        msg = g_strdup_printf (_("Authentication failure,please retry after %d seconds"), (int)elapsed);
        st_label_set_text ((StLabel *)self->message_label, msg);
        g_free (msg);
        // st_tooltip_set_source ();
        return TRUE;
    }
}

static void
remove_idle_monitor (CdosScreenSaver *self)
{
    if (self->idle_watch_id)
    {
        meta_idle_monitor_remove_watch (self->idle_monitor, self->idle_watch_id);
        self->idle_watch_id = 0;
    }
    if (self->active_watch_id)
    {
        meta_idle_monitor_remove_watch (self->idle_monitor, self->active_watch_id);
        self->active_watch_id = 0;
    }
    if (self->timeout_hide_id)
    {
        g_source_remove (self->timeout_hide_id);
        self->timeout_hide_id = 0;
    }
}

static void
active_monitor_cb (MetaIdleMonitor *monitor,
                   guint            watch_id,
                   CdosScreenSaver *self)
{
    self->active_watch_id = 0;
    g_source_remove (self->timeout_hide_id);
    self->timeout_hide_id = 0;
}

static gboolean
hide_contents (CdosScreenSaver *self)
{
    self->timeout_hide_id = 0;
    if (self->menu)
        cdos_popup_menu_close ((CdosPopupMenuBase *)self->menu, FALSE);
    on_cancel_clicked (NULL, 0, self);
    return FALSE;
}

static void
idle_monitor_cb (MetaIdleMonitor *monitor,
                 guint            watch_id,
                 CdosScreenSaver *self)
{
    st_label_set_text ((StLabel *)self->message_label, _("Timeout"));

    self->timeout_hide_id = g_timeout_add_seconds (5, (GSourceFunc)hide_contents, self);
    self->active_watch_id = meta_idle_monitor_add_user_active_watch (self->idle_monitor,
                                                                     (MetaIdleMonitorWatchFunc)active_monitor_cb,
                                                                     self,
                                                                     NULL);

}

static void
on_verify_signal (GDBusProxy      *proxy,
                  const gchar     *sender,
                  const gchar     *signal,
                  GVariant        *variant,
                  CdosScreenSaver *self)
{
    if (proxy != self->proxy || !self->is_active || self->state == VERIFY_END)
        return;

    g_debug ("%s: sender(%s) signal(%s)", __func__, sender, signal);
    self->verify_success = FALSE;
    if (g_strcmp0 (signal, "Message") == 0)
    {
        const char *message;
        if (!g_variant_is_of_type (variant, G_VARIANT_TYPE ("(s)")))
            return;
        g_variant_get (variant, "(&s)", &message);
        st_label_set_text ((StLabel *)self->text_info_label, _(message));
        st_button_set_label ((StButton *)self->unlock_button, _("OK"));
        clutter_actor_show (self->text_info_label);
        clutter_actor_hide (self->prompt_entry);
        g_debug ("%s", message);
        self->skip_unlock = TRUE;
        clutter_actor_grab_key_focus ((ClutterActor *)self);
    }
    else if (g_strcmp0 (signal, "Error") == 0)
    {
        const char *message;
        if (!g_variant_is_of_type (variant, G_VARIANT_TYPE ("(s)")))
            return;
        g_variant_get (variant, "(&s)", &message);
        st_label_set_text ((StLabel *)self->text_info_label, _(message));
        st_button_set_label ((StButton *)self->unlock_button, _("OK"));
        clutter_actor_show (self->text_info_label);
        clutter_actor_hide (self->prompt_entry);
        g_debug ("%s", message);
        self->skip_unlock = TRUE;
        clutter_actor_grab_key_focus ((ClutterActor *)self);
    }
    else if (g_strcmp0 (signal, "SecretInfoQuery") == 0 ||
             g_strcmp0 (signal, "InfoQuery") == 0)
    {
        self->skip_unlock = FALSE;
        clutter_actor_hide (self->text_info_label);
        clutter_actor_show (self->prompt_entry);
        const char *query;
        if (!g_variant_is_of_type (variant, G_VARIANT_TYPE ("(s)")))
            return;
        g_variant_get (variant, "(&s)", &query);
        if (g_str_has_prefix (query, "Password:"))
            st_entry_set_hint_text ((StEntry *)self->prompt_entry, _("Password"));
        else
            st_entry_set_hint_text ((StEntry *)self->prompt_entry, _(query));

        clutter_actor_show (self->prompt_entry);
        clutter_actor_grab_key_focus (self->prompt_entry);
        self->state = ANSWER_QUERY;
        if (self->cached_password)
            answer_query (self);
    }
    else if (g_strcmp0 (signal, "VerificationFailed") == 0)
    {
        const char *message;
        if (!g_variant_is_of_type (variant, G_VARIANT_TYPE ("(s)")))
            return;
        g_variant_get (variant, "(&s)", &message);
        g_debug ("%s", message);
        gboolean is_message = (g_strcmp0 (message, "Timeout") == 0 ||
                               g_strcmp0 (message, "Canceled") == 0);
        if (is_message)
        {
            if (g_strcmp0 (message, "Timeout"))
                st_label_set_text ((StLabel *)self->message_label, _(message));
        }
        else
        {
            st_entry_set_text ((StEntry *)self->prompt_entry, NULL);

            struct timespec ts;
            clock_gettime (CLOCK_REALTIME, &ts);
            clock_gettime (CLOCK_REALTIME, &self->last_locked_time);
            int error_time = dbus_get_account_lock_info (self, "getPasswdErrTimes");
            if (error_time < 0)
                error_time = MAX_RETRIES;

            if (self->retry_count > 0)
                self->retry_count--;
            if (self->retry_count > 0)
            {
                gchar *msg = g_strdup_printf (_("Password wrong, please retry again(remaining %u times)"), self->retry_count);
                st_label_set_text ((StLabel *)self->message_label, msg);
                g_free (msg);
            }
            else if (error_time > 0 && self->retry_count == 0)
            {
                gchar *msg;
                int account_time, interval_time;
                account_time = dbus_get_account_lock_info (self, "getAccountLockTime");
                if (account_time < 0)
                    account_time = LOCK_TIME;
                interval_time = dbus_get_account_lock_info (self, "getIntervalTime");
                if (interval_time < 0)
                    interval_time = ADD_LOCK_TIME;

                int real_lock_time = self->over_retry * interval_time + account_time;
                msg = g_strdup_printf (_("Authentication failure,please retry after %d seconds"), real_lock_time);
                st_label_set_text ((StLabel *)self->message_label, msg);
                g_free (msg);
                self->over_retry++;
                remove_idle_monitor (self);
                self->prompt_lock_id = g_timeout_add_seconds (1, (GSourceFunc)change_message, self);
            }
            else
                st_label_set_text ((StLabel *)self->message_label, _(message));
        }

        verification_failed (self);
    }
    else if (g_strcmp0 (signal, "VerificationAbort") == 0)
    {
        verification_failed (self);
    }
    else if (g_strcmp0 (signal, "VerificationComplete") == 0 &&
             g_variant_is_of_type (variant, G_VARIANT_TYPE_UNIT))
    {
        if (self->skip_unlock)
        {
            self->verify_success = TRUE;
            return;
        }
        else
            verification_complete (self);
    }
}

static void
verification_failed (CdosScreenSaver *self)
{
    self->state = VERIFY_END;
    g_clear_object (&self->proxy);
    g_clear_object (&self->fp_proxy);
    g_clear_pointer (&self->cached_password, g_free);
}

static void
verification_complete (CdosScreenSaver *self)
{
    CdosLayoutManager *layout;

    if (!self->is_modal)
        return;

    cdos_pop_modal ((ClutterActor *)self, 0);
    self->is_modal = FALSE;
    self->skip_unlock = FALSE;
    self->verify_success = FALSE;
    self->auto_unlock = FALSE;

    layout = cdos_layout_manager_get_default ();
    cdos_layout_manager_remove_chrome (layout, CLUTTER_ACTOR (self));
    clutter_actor_hide (CLUTTER_ACTOR (self));
    clutter_actor_hide (self->contents);
    clutter_actor_hide (self->text_info_label);
    self->contents_state = CS_HIDE;
    st_entry_set_text ((StEntry *)self->prompt_entry, NULL);

    /* ClutterColor color = {0, 0, 0, 90};
    clutter_actor_set_background_color (self->mask_actor, &color); */

    if (self->source_added_id)
    {
        g_signal_handler_disconnect (self->message_tray, self->source_added_id);
        self->source_added_id = 0;
    }
    active_changed (self, FALSE);
    protect_active_changed (self, FALSE);
    disarm_protection_events (self);
    self->screen_request = SCREEN_REQUEST_NONE;
    self->active_since = 0;

    //meta_cursor_tracker_set_pointer_visible (meta_cursor_tracker_get_for_display (NULL), TRUE);

    g_clear_object (&self->proxy);
    g_clear_object (&self->fp_proxy);
    g_clear_pointer (&self->cached_password, g_free);

    if (self->cached_clipboard)
        st_clipboard_set_text (st_clipboard_get_default (), ST_CLIPBOARD_TYPE_CLIPBOARD, self->cached_clipboard);
    g_clear_pointer (&self->cached_clipboard, g_free);

    int error_time = dbus_get_account_lock_info (self, "getPasswdErrTimes");
    if (error_time < 0)
        error_time = MAX_RETRIES;

    self->state = VERIFY_END;
    self->retry_count = error_time;
    self->over_retry = 0;
    self->last_locked_time.tv_sec = 0;

    remove_idle_monitor (self);
}

static void
fprint_proxy_check_signals (GDBusProxy      *proxy,
                            const gchar     *sender,
                            const gchar     *signal,
                            GVariant        *parameters,
                            CdosScreenSaver *self)
{
    GVariantIter iter;
    GVariant *child;
    g_autofree gchar *status = NULL;

    if (g_strcmp0 (signal, "verifyStatusChange"))
        return;

    g_variant_iter_init (&iter, parameters);
    child = g_variant_iter_next_value (&iter);
    status = g_strdup (g_variant_get_string (child, NULL));
    g_variant_unref (child);

    if (g_strcmp0 (status, "verify-success") == 0)
    {
        on_verify_signal (NULL, NULL, "VerificationComplete", NULL, self);
    }
    else if (g_strcmp0 (status, "verify-reject") == 0)
    {
        st_label_set_text ((StLabel *)self->message_label, "指纹已禁用。请输入密码登录");
    }
    else if (g_strcmp0 (status, "verify-error") == 0)
    {
        GVariant *variant = g_variant_new ("(ss)", "", "指纹识别错误");
        on_verify_signal (NULL, NULL, "VerificationFailed", variant, self);
    }
}

static void
cancel_done (GDBusProxy *proxy,
             GAsyncResult *res,
             CdosScreenSaver *self)
{
    GVariant *v;
    GError *error = NULL;

    v = g_dbus_proxy_call_finish (proxy, res, &error);
    if (error)
    {
        g_debug ("%s %s", __func__, error->message);
        g_clear_error (&error);
    }
    if (v)
        g_variant_unref (v);

    if (proxy == self->proxy)
        verification_failed (self);
    g_object_unref (self);
}

static gboolean
verifier_reply_succeeded (GDBusProxy *proxy, GAsyncResult *result)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GVariant) reply = g_dbus_proxy_call_finish (proxy, result, &error);
    gboolean accepted = FALSE;

    if (reply && g_variant_is_of_type (reply, G_VARIANT_TYPE ("(b)")))
        g_variant_get (reply, "(b)", &accepted);
    else if (error)
        g_debug ("Screen verifier: %s", error->message);

    return accepted;
}

static void
begin_verification_done (GDBusProxy *proxy,
                         GAsyncResult *result,
                         gpointer user_data)
{
    g_autoptr(CdosScreenSaver) self = user_data;
    gboolean accepted = verifier_reply_succeeded (proxy, result);

    if (proxy == self->proxy && !accepted)
        verification_failed (self);
}

static void
register_verification_done (GDBusProxy *proxy,
                            GAsyncResult *result,
                            gpointer user_data)
{
    g_autoptr(CdosScreenSaver) self = user_data;
    gboolean accepted = verifier_reply_succeeded (proxy, result);

    if (proxy != self->proxy || self->state != VERIFY_BEGIN)
        return;

    if (!accepted)
    {
        verification_failed (self);
        return;
    }

    g_dbus_proxy_call (proxy, "BeginVerification", NULL, G_DBUS_CALL_FLAGS_NONE,
                       -1, NULL, (GAsyncReadyCallback) begin_verification_done,
                       g_object_ref (self));
}

static void
answer_query (CdosScreenSaver *self)
{
    if (!self->proxy || self->state != ANSWER_QUERY || !self->cached_password)
        return;

    self->state = VERIFYING;
    g_dbus_proxy_call (self->proxy, "AnswerQuery",
                       g_variant_new ("(s)", self->cached_password),
                       G_DBUS_CALL_FLAGS_NONE, -1, NULL,
                       (GAsyncReadyCallback) begin_verification_done,
                       g_object_ref (self));
    g_clear_pointer (&self->cached_password, g_free);
}

/*
 * 缓存剪切板内容。
 * 将剪切板清空，防止剪切板被粘贴到密码框
 */
static void
cache_clipboard_text (StClipboard *clipboard,
                      const gchar *text,
                      CdosScreenSaver *self)
{
    st_clipboard_set_text (clipboard, ST_CLIPBOARD_TYPE_CLIPBOARD, "");

    if (text)
        self->cached_clipboard = g_strdup (text);
}

static void
on_source_added (CdosMessageTray *message_tray, CdosSource *source, CdosScreenSaver *self)
{
    if (self->is_active)
    {
        GError *error = NULL;
        g_dbus_connection_emit_signal (self->connection,
                                       SCREESAVER_DBUS_NAME,
                                       SCREESAVER_PATH,
                                       SCREESAVER_INTERFACE,
                                       "WakeUpScreen",
                                       NULL,
                                       &error);
        if (error)
        {
            g_warning ("emit WakeUpScreen: %s", error->message);
            g_error_free (error);
        }
    }
}

static void
send_escape_event (CdosScreenSaver *self)
{
    XKeyEvent xkevent;
    Display *xdisplay;
    MetaX11Display *x11display;
    Window xwindow;
    Window xrootwindow;

    guint16 keycode = 9;

    MetaDisplay *display;

    display = cdos_global_get_display (global);
    x11display = meta_display_get_x11_display (display);
    xrootwindow = clutter_x11_get_root_window ();
    xdisplay = meta_x11_display_get_xdisplay (x11display);
    xwindow = xrootwindow;

    int revert;
    XGetInputFocus(xdisplay, &xwindow, &revert);
    g_debug ("%s 0x%lx", __func__, xwindow);
    {
      xkevent.display = xdisplay;
      xkevent.window = xwindow;
      xkevent.root = xrootwindow;
      xkevent.subwindow = None;
      xkevent.time = CurrentTime;
      xkevent.x = 1;
      xkevent.y = 1;
      xkevent.x_root = 1;
      xkevent.y_root = 1;
      xkevent.state = 0;
      xkevent.same_screen = True;
      xkevent.keycode = keycode;

      xkevent.type = KeyPress;
      XSendEvent (xdisplay, xwindow, False, 0, (XEvent *)&xkevent);
      XFlush (xdisplay);

      /* If the application takes a grab on KeyPress, we don't
       * want to send it a KeyRelease. There's no good way of
       * knowing whether a tray icon will take a grab, so just
       * assume it does, and don't send the KeyRelease. That might
       * make the tracking for key events messed up if it doesn't take
       * a grab, but the tray icon won't get key focus in normal cases,
       * so let's hope this isn't too damaging...
       */
      xkevent.type = KeyRelease;
      XSendEvent (xdisplay, xwindow, False, 0, (XEvent *)&xkevent);
      XFlush (xdisplay);
    }
}

static void
disarm_protection_events (CdosScreenSaver *self)
{
    g_clear_signal_handler (&self->protection_event_id, self->stage);
}

static void
show_lock_view (CdosScreenSaver *self)
{
    disarm_protection_events (self);
    if (self->protection_overlay)
        clutter_actor_hide (self->protection_overlay);

    show_calendar (self, FALSE);
    active_changed (self, TRUE);
    protect_active_changed (self, FALSE);
    self->screen_request = SCREEN_REQUEST_LOCK;
}

static gboolean
on_protected_input (ClutterActor *stage, ClutterEvent *event, CdosScreenSaver *self)
{
    if (self->screen_request != SCREEN_REQUEST_PROTECTION || !self->protect_active)
        return CLUTTER_EVENT_PROPAGATE;

    switch (clutter_event_type (event))
    {
    case CLUTTER_KEY_PRESS:
    case CLUTTER_BUTTON_PRESS:
    case CLUTTER_MOTION:
    case CLUTTER_TOUCH_BEGIN:
        show_lock_view (self);
        return CLUTTER_EVENT_STOP;
    default:
        return CLUTTER_EVENT_PROPAGATE;
    }
}

static void
show_protection_view (CdosScreenSaver *self)
{
    if (self->contents_state != CS_HIDE || self->protect_active)
        return;

    clutter_actor_hide (self->calendar);
    clutter_actor_show (self->protection_overlay);
    self->screen_request = SCREEN_REQUEST_PROTECTION;
    self->protection_event_id = g_signal_connect (
        self->stage, "captured-event", G_CALLBACK (on_protected_input), self);
    protect_active_changed (self, TRUE);
}

static gboolean
activate_screen (CdosScreenSaver *self, ScreenRequest request)
{
    if (!self->stage || !self->protection_overlay)
        return FALSE;

    if (self->is_modal)
    {
        if (request == SCREEN_REQUEST_PROTECTION)
            show_protection_view (self);
        else if (self->protect_active)
            show_lock_view (self);
        return TRUE;
    }

    ClutterActor *actor = CLUTTER_ACTOR (self);
    CdosLayoutManager *layout;

    self->is_modal = cdos_push_modal (actor, 0, 0, CDOS_ACTION_MODE_LOCK_SCREEN);
    if (!self->is_modal)
    {
        self->is_modal = cdos_push_modal (actor,
                                          0,
                                          META_MODAL_POINTER_ALREADY_GRABBED,
                                          CDOS_ACTION_MODE_LOCK_SCREEN);
    }
    if (!self->is_modal)
    {
        if (clutter_check_windowing_backend (CLUTTER_WINDOWING_X11))
        {
            send_escape_event (self);
            sleep(1);
            self->is_modal = cdos_push_modal (actor, 0, 0, CDOS_ACTION_MODE_LOCK_SCREEN);
        }
        /*
        cdos_notify_error (_("Unable lock screen"),
                           _("Lock was blocked by another application."));
        */
        if (!self->is_modal)
            return FALSE;
    }
    //meta_cursor_tracker_set_pointer_visible (meta_cursor_tracker_get_for_display (NULL), FALSE);

    clutter_actor_show (actor);
    layout = cdos_layout_manager_get_default ();
    cdos_layout_manager_add_chrome (layout, actor, AFFECT_INPUT_REGION | ABOVE_TOP_WINDOW_GROUP);

    if (!clutter_actor_has_key_focus (actor))
        clutter_stage_set_key_focus (CLUTTER_STAGE (self->stage), actor);

    self->active_since = g_get_monotonic_time ();
    if (request == SCREEN_REQUEST_PROTECTION)
        show_protection_view (self);
    else
        show_lock_view (self);

    StClipboard *clipboard;
    clipboard = st_clipboard_get_default ();
    st_clipboard_get_text (clipboard, ST_CLIPBOARD_TYPE_CLIPBOARD, (StClipboardCallbackFunc) cache_clipboard_text, self);

    if (!self->message_tray)
        self->message_tray = cdos_message_tray_get_default ();
    self->source_added_id = g_signal_connect (self->message_tray,
                                              "source-added",
                                              G_CALLBACK (on_source_added),
                                              self);
    return TRUE;
}

static void
cs_lock_screen (CdosScreenSaver *self)
{
    activate_screen (self, SCREEN_REQUEST_LOCK);
}

static gboolean
cs_unlock_screen (CdosScreenSaver *self)
{
    GError *error = NULL;

    if (!self->is_active)
        return TRUE;

    if (self->prompt_lock_id)
        return FALSE;

    if (self->proxy)
        return TRUE;

    self->proxy = g_dbus_proxy_new_for_bus_sync (G_BUS_TYPE_SESSION,
                                                 G_DBUS_PROXY_FLAGS_NONE,
                                                 NULL,
                                                 "org.cdos.ScreenSaver.UserVerifier",
                                                 "/org/cdos/ScreenSaver/UserVerifier",
                                                 "org.cdos.ScreenSaver.UserVerifier",
                                                 NULL,
                                                 &error);

    if (self->proxy == NULL)
    {
        g_warning ("Couldn't create org.cdos.ScreenSaver.UserVerifier proxy: %s", error->message);
        g_error_free (error);
        return FALSE;
    }
    g_signal_connect (self->proxy, "g-signal", G_CALLBACK(on_verify_signal), self);

    self->state = VERIFY_BEGIN;
    st_label_set_text ((StLabel *)self->message_label, "");
    g_dbus_proxy_call (self->proxy, "RegistVerifyInfo",
                       g_variant_new ("(s)", self->service),
                       G_DBUS_CALL_FLAGS_NONE, -1, NULL,
                       (GAsyncReadyCallback) register_verification_done,
                       g_object_ref (self));
    if (self->cached_password)
        return TRUE;

    if (!self->fp_proxy)
    {
        self->fp_proxy = g_dbus_proxy_new_sync (self->system_connection,
                                                G_DBUS_PROXY_FLAGS_NONE,
                                                NULL,                      /* GDBusInterfaceInfo */
                                                "com.nfs.Fingerprint", /* name */
                                                "/com/nfs/FingerprintObject", /* object path */
                                                "com.nfs.fingerprint",        /* interface */
                                                NULL,                      /* GCancellable */
                                                &error);
    }
    if (self->fp_proxy)
    {
        GVariant *res;
        res = g_dbus_proxy_call_sync (self->fp_proxy,
                                      "verifyStartAndSetTryCount",
                                      g_variant_new ("(si)", g_get_user_name (), self->retry_count),
                                      G_DBUS_CALL_FLAGS_NONE,
                                      -1,
                                      NULL,
                                      &error);
        gint r;
        if (!error)
        {
            g_variant_get (res, "(i)", &r);
            if (r == 0)
            {
                st_label_set_text ((StLabel *)self->message_label, "输入密码或扫描指纹登录");
                g_signal_connect (self->fp_proxy,
                        "g-signal",
                        G_CALLBACK (fprint_proxy_check_signals),
                        self);
            }
        }
    }
    return TRUE;
}

static UnlockResult
request_password_unlock (CdosScreenSaver *self, const char *password)
{
    if (!self->is_active)
        return UNLOCK_ALREADY_INACTIVE;
    if (self->prompt_lock_id || !self->is_modal)
        return UNLOCK_UNAVAILABLE;
    if (password[0] == '\0')
        return UNLOCK_EMPTY_PASSWORD;
    if (self->state == VERIFYING || self->cached_password ||
        (self->proxy && self->state == VERIFY_END))
        return UNLOCK_UNAVAILABLE;

    self->cached_password = g_strdup (password);

    if (self->state == ANSWER_QUERY)
        answer_query (self);
    else if (!cs_unlock_screen (self))
    {
        g_clear_pointer (&self->cached_password, g_free);
        return UNLOCK_UNAVAILABLE;
    }

    return UNLOCK_ACCEPTED;
}

static void
handle_method_call (GDBusConnection *connection G_GNUC_UNUSED,
                    const gchar *sender,
                    const gchar *object_path G_GNUC_UNUSED,
                    const gchar *interface,
                    const gchar *method,
                    GVariant    *parameters,
                    GDBusMethodInvocation *invocation,
                    CdosScreenSaver *self)
{
    g_debug ("%s: %s %s", __func__, interface, method);

    if (g_strcmp0 (method, "Lock") == 0)
    {
        cs_lock_screen (self);
        g_dbus_method_invocation_return_value (invocation, NULL);
    }
    else if (g_strcmp0 (method, "Unlock") == 0)
    {
        const char *password;
        g_variant_get (parameters, "(&s)", &password);
        g_dbus_method_invocation_return_value (invocation,
            g_variant_new ("(i)", request_password_unlock (self, password)));
    }
    else if (g_strcmp0 (method, "UnlockReady") == 0)
    {
        if (self->is_active && self->contents_state == CS_HIDE)
            show_password_prompt (self);
        g_dbus_method_invocation_return_value (invocation, g_variant_new ("(b)", self->is_active));
    }
    else if (g_strcmp0 (method, "GetActive") == 0)
    {
        g_dbus_method_invocation_return_value (invocation, g_variant_new ("(b)", self->is_active));
    }
    else if (g_strcmp0 (method, "GetProtectActive") == 0)
    {
        g_dbus_method_invocation_return_value (invocation, g_variant_new ("(b)", self->protect_active));
    }
    else if (g_strcmp0 (method, "GetActiveTime") == 0)
    {
        guint32 elapsed = self->active_since == 0 ? 0 :
            (guint32) ((g_get_monotonic_time () - self->active_since) / G_USEC_PER_SEC);
        g_dbus_method_invocation_return_value (invocation, g_variant_new ("(u)", elapsed));
    }
    else if (g_strcmp0 (method, "ProtectScreen") == 0)
    {
        if (activate_screen (self, SCREEN_REQUEST_PROTECTION))
            g_dbus_method_invocation_return_value (invocation, NULL);
        else
            g_dbus_method_invocation_return_error (invocation, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                                    "Unable to protect the screen");
    }
    else if (g_strcmp0 (method, "SetActive") == 0)
    {
        g_dbus_method_invocation_return_value (invocation, NULL);
    }
}

static void
active_changed (CdosScreenSaver *self, gboolean active)
{
    if (self->is_active != active)
    {
        GError *error = NULL;
        self->is_active = active;
        g_signal_emit (self, signals[ACTIVE_CHANGED], 0, active);
        g_dbus_connection_emit_signal (self->connection,
                                       NULL,
                                       SCREESAVER_PATH,
                                       SCREESAVER_INTERFACE,
                                       "ActiveChanged",
                                       g_variant_new ("(b)", active),
                                       &error);
        if (error)
        {
            g_warning ("%s", error->message);
            g_error_free (error);
        }
    }
}

static void
protect_active_changed (CdosScreenSaver *self, gboolean active)
{
    if (self->protect_active == active)
        return;

    self->protect_active = active;
    g_signal_emit (self, signals[PROTECT_ACTIVE_CHANGED], 0, active);
    if (self->connection)
        g_dbus_connection_emit_signal (self->connection, NULL, SCREESAVER_PATH,
                                       SCREESAVER_INTERFACE, "ProtectActiveChanged",
                                       g_variant_new ("(b)", active), NULL);
}

static void
on_screensaver_dbus_acquried (GDBusConnection *conn,
                              const gchar *name,
                              CdosScreenSaver *self)
{
    GError *error = NULL;
    self->bus_registration_id = g_dbus_connection_register_object (
        conn, SCREESAVER_PATH, self->dbus_node_info->interfaces[0],
        &interface_vtable, self, NULL, &error);
    if (!self->bus_registration_id)
    {
        g_warning ("%s: %s", __func__, error->message);
        g_error_free (error);
        return;
    }
}

static gboolean
is_cdrom (void)
{
    gboolean ret = FALSE;
    int fd = 0;
    gchar buffer[80]= {0};
    const gchar *file = "/proc/cmdline";
    fd = open (file, O_RDONLY);
    if (fd > 0)
    {
        int sz = read (fd, (void *)buffer, 80);
        if (sz > 0 && strstr (buffer, "file=/cdrom"))
        {
            ret = TRUE;
        }
    }
    close (fd);

    return ret;
}

static void
on_presence_status_changed (CdosSessionPresence *presence,
                            guint status,
                            CdosScreenSaver *self)
{
    g_debug ("%s:%s %d", __FILE__, __func__, status);

    if (status == CDOS_SESSION_IDLE)
    {
        if (is_cdrom ())
            return;

        cs_lock_screen (self);
    }
    else
    {
        //cs_unlock_screen (self);
        if (self->is_active && !clutter_actor_is_visible (self->contents))
            clutter_actor_grab_key_focus ((ClutterActor *)self);
    }
}

static void
on_contents_hidden (ClutterTimeline *tml,
                    CdosScreenSaver *self)
{
    remove_idle_monitor (self);
    clutter_actor_hide (self->contents);
    self->contents_state = CS_HIDE;
    g_signal_handlers_disconnect_by_data (tml, self);
    g_clear_pointer (&self->cached_password, g_free);
    st_entry_set_text ((StEntry *)self->prompt_entry, "");
    st_label_set_text ((StLabel *)self->text_info_label, "");

    //meta_cursor_tracker_set_pointer_visible (meta_cursor_tracker_get_for_display (NULL), FALSE);
    clutter_actor_grab_key_focus ((ClutterActor *)self);

    if (self->dialog)
        clutter_actor_hide ((ClutterActor *)self->dialog);
}

static void
on_calendar_hidden (ClutterTimeline *tml,
                    CdosScreenSaver *self)
{
    clutter_actor_hide (self->calendar);
    g_signal_handlers_disconnect_by_data (tml, self);
}

static void
hide_calendar (CdosScreenSaver *self)
{
    MetaRectangle geometry;
    gfloat x, y;
    gfloat nat_w, nat_h;
    meta_display_get_monitor_geometry (cdos_global_get_display (self->global),
                                      self->monitor,
                                      &geometry);
    clutter_actor_get_preferred_size (self->calendar, NULL, NULL, &nat_w, &nat_h);

    clutter_actor_set_opacity (self->calendar, 255);
    x = geometry.x + (geometry.width - nat_w) / 2;
    y = geometry.y - nat_h - 100;
    ClutterTransition *transition = cdos_transition_simple (self->calendar,
                                                            CLUTTER_EASE_OUT,
                                                            250,
                                                            "opacity", 0,
                                                            "x", x,
                                                            "y", y,
                                                            NULL);
    g_signal_connect (transition, "completed", G_CALLBACK (on_calendar_hidden), self);
}

static const gchar *
get_date_format (void)
{
    const gchar *format;
    const gchar *lc_time;
    lc_time = g_getenv ("LC_TIME"); 
    g_debug ("%s:: lc_time = %s", __func__, lc_time);
    if (g_strcmp0 (lc_time, "zh_CN.UTF-8") == 0)
        format = "%m月%d日 %A";
    else 
        format = "%m/%d  %A";
    return format; 
}

static gboolean
update_time (CdosScreenSaver *self)
{
    GDateTime *now = g_date_time_new_now_local ();
    gchar *time = g_date_time_format (now, "%H:%M");
    gchar *date = g_date_time_format (now, get_date_format ());
    //gchar *date = g_date_time_format (now, "%b%e  %A");
    st_label_set_text ((StLabel *)self->time_label, time);
    st_label_set_text ((StLabel *)self->date_label, date);

    g_free (time);
    g_free (date);
    g_date_time_unref (now);

    return TRUE;
}

static void
show_calendar (CdosScreenSaver *self, gboolean animate)
{
    GDateTime *now = g_date_time_new_now_local ();
    gchar *time = g_date_time_format (now, "%H:%M");
    //gchar *date = g_date_time_format (now, "%x  %A");
    gchar *date = g_date_time_format (now, get_date_format ());
    st_label_set_text ((StLabel *)self->time_label, time);
    st_label_set_text ((StLabel *)self->date_label, date);

    g_free (time);
    g_free (date);
    g_date_time_unref (now);

    self->time_update_id = g_timeout_add_seconds (1, (GSourceFunc) update_time, self);

    MetaRectangle geometry;
    gfloat orig_x, orig_y, dest_x, dest_y;
    gfloat nat_w, nat_h;
    meta_display_get_monitor_geometry (cdos_global_get_display (self->global),
                                       self->monitor,
                                       &geometry);
    clutter_actor_get_preferred_size (self->calendar, NULL, NULL, &nat_w, &nat_h);

    dest_x = geometry.x + (geometry.width - nat_w) / 2;
    dest_y = geometry.y + 230;
    if (!animate)
    {
        clutter_actor_set_position (self->calendar, dest_x, dest_y);
        clutter_actor_set_opacity (self->calendar, 255);
        clutter_actor_show (self->calendar);
        return;
    }

    orig_x = dest_x;
    orig_y = geometry.y - nat_h - 100;
    clutter_actor_set_position (self->calendar, orig_x, orig_y);
    clutter_actor_set_opacity (self->calendar, 0);
    clutter_actor_show (self->calendar);
    cdos_transition_simple (self->calendar,
                            CLUTTER_EASE_IN,
                            250,
                            "opacity", 255,
                            "x", dest_x,
                            "y", dest_y,
                            NULL);
}

static void
real_logout (void)
{
    cdos_session_logout (2);
}

static void
logout (CdosPopupBaseMenuItem *item,
        ClutterEvent *event,
        gboolean keep_menu,
        CdosScreenSaver *self)
{
    if (cdos_session_get_inhibited_actions () ^ GSM_INHIBITOR_FLAG_LOGOUT)
    {
        real_logout ();
        return;
    }
    cdos_message_dialog_set_title (self->dialog, _("Log out"));
    cdos_message_dialog_set_message (self->dialog,
                                     _("The current user has unsaved data."
                                       "Forced logout may cause the user's data to be lost."
                                       "\nAre you sure to continue logout?"));
    cdos_message_dialog_set_callback (self->dialog, (GCallback)real_logout, NULL);
    clutter_actor_set_child_above_sibling ((ClutterActor *)self, (ClutterActor *)self->dialog, NULL);
    clutter_actor_show ((ClutterActor *)self->dialog);
}

static void
real_shutdown (void)
{
    cdos_login_manager_power_off (cdos_login_manager_new (), FALSE);
}

static void
shutdown (CdosPopupBaseMenuItem *item,
          ClutterEvent *event,
          gboolean keep_menu,
          CdosScreenSaver *self)
{
    if (cdos_session_get_inhibited_actions () ^ GSM_INHIBITOR_FLAG_LOGOUT)
    {
        real_shutdown ();
        return;
    }
    cdos_message_dialog_set_title (self->dialog, _("Shutdown"));
    cdos_message_dialog_set_message (self->dialog,
                                     _("The current user has unsaved data."
                                       "Forced shutdown may cause the user's data to be lost."
                                       "\nAre you sure to continue shutdown?"));
    cdos_message_dialog_set_callback (self->dialog, (GCallback)real_shutdown, NULL);
    clutter_actor_set_child_above_sibling ((ClutterActor *)self, (ClutterActor *)self->dialog, NULL);
    clutter_actor_show ((ClutterActor *)self->dialog);
    clutter_actor_grab_key_focus ((ClutterActor *)self->dialog);
}

static void
real_reboot (void)
{
    cdos_login_manager_reboot (cdos_login_manager_new (), FALSE);
}

static void
reboot (CdosPopupBaseMenuItem *item,
        ClutterEvent *event,
        gboolean keep_menu,
        CdosScreenSaver *self)
{
    if (cdos_session_get_inhibited_actions () ^ GSM_INHIBITOR_FLAG_LOGOUT)
    {
        real_reboot ();
        return;
    }
    cdos_message_dialog_set_title (self->dialog, _("Reboot"));
    cdos_message_dialog_set_message (self->dialog,
                                     _("The current user has unsaved data."
                                       "Forced reboot may cause the user's data to be lost."
                                       "\nAre you sure to continue reboot?"));
    cdos_message_dialog_set_callback (self->dialog, (GCallback)real_reboot, NULL);
    clutter_actor_set_child_above_sibling ((ClutterActor *)self, (ClutterActor *)self->dialog, NULL);
    clutter_actor_show ((ClutterActor *)self->dialog);
    clutter_actor_grab_key_focus ((ClutterActor *)self->dialog);
}

static void
real_hibernate (void)
{
    pid_t status1, status2;
    status1 = system("sed \"s/yes/no/g\" /etc/cdos-fastboot/cdos-fastboot.conf > /tmp/cdos-fastboot-tmp");
    status2 = system("cat /tmp/cdos-fastboot-tmp > /etc/cdos-fastboot/cdos-fastboot.conf");
    if (status1 == -1 || status2 == -1){
        printf("system error \n");
    }
    cdos_util_spawn_command_line("dbus-send --system --print-reply --dest=\"org.freedesktop.login1\" /org/freedesktop/login1 org.freedesktop.login1.Manager.Hibernate boolean:'true'");
}

static void
hibernate (CdosPopupBaseMenuItem *item,
        ClutterEvent *event,
        gboolean keep_menu,
        CdosScreenSaver *self)
{
    if (cdos_session_get_inhibited_actions () ^ GSM_INHIBITOR_FLAG_LOGOUT)
    {
        real_hibernate ();
        return;
    }
    cdos_message_dialog_set_title (self->dialog, _("Hibernate"));
    cdos_message_dialog_set_message (self->dialog,
                                     _("The current user has unsaved data."
                                       "Forced hibernate may cause the user's data to be lost."
                                       "\nAre you sure to continue hibernate?"));
    cdos_message_dialog_set_callback (self->dialog, (GCallback)real_hibernate, NULL);
    clutter_actor_set_child_above_sibling ((ClutterActor *)self, (ClutterActor *)self->dialog, NULL);
    clutter_actor_show ((ClutterActor *)self->dialog);
    clutter_actor_grab_key_focus ((ClutterActor *)self->dialog);
}

static void
real_suspend (void)
{
    cdos_util_spawn_command_line("dbus-send --system --print-reply --dest=\"org.freedesktop.login1\" /org/freedesktop/login1 org.freedesktop.login1.Manager.Suspend boolean:'true'");
}

static void
suspend (CdosPopupBaseMenuItem *item,
        ClutterEvent *event,
        gboolean keep_menu,
        CdosScreenSaver *self)
{
    if (cdos_session_get_inhibited_actions () ^ GSM_INHIBITOR_FLAG_LOGOUT)
    {
        real_suspend ();
        return;
    }
    cdos_message_dialog_set_title (self->dialog, _("Suspend"));
    cdos_message_dialog_set_message (self->dialog,
                                     _("The current user has unsaved data."
                                       "Forced suspend may cause the user's data to be lost."
                                       "\nAre you sure to continue suspend?"));
    cdos_message_dialog_set_callback (self->dialog, (GCallback)real_suspend, NULL);
    clutter_actor_set_child_above_sibling ((ClutterActor *)self, (ClutterActor *)self->dialog, NULL);
    clutter_actor_show ((ClutterActor *)self->dialog);
    clutter_actor_grab_key_focus ((ClutterActor *)self->dialog);
}

static void
on_power_clicked (StButton *btn,
                  gint      button,
                  CdosScreenSaver *self)
{
    if (!self->menu)
    {
        self->menu = cdos_popup_menu_new_with_params (self->power_button, 0.5, ST_SIDE_BOTTOM);
        clutter_actor_add_child ((ClutterActor *)self->stage, (ClutterActor *)self->menu);
        CdosPopupMenuBase *menu = (CdosPopupMenuBase *)self->menu;
        st_widget_add_style_class_name ((StWidget *)menu, "cs-menu");
        //cdos_popup_menu_set_arrow_alignment (self->menu, 1);
        CdosPopupMenuManager *manager = cdos_popup_menu_manager_new (self->power_button);
        cdos_popup_menu_manager_add_menu (manager, menu, -1);
        if (check_acpi_supports ("S3") == TRUE)
            cdos_popup_menu_base_add_action (menu, _("Suspend"), (GCallback)suspend, self);
        if (check_acpi_supports ("S4") == TRUE)
            cdos_popup_menu_base_add_action (menu, _("Hibernate"), (GCallback)hibernate, self);
        cdos_popup_menu_base_add_action (menu, _("Log out"), (GCallback)logout, self);
        cdos_popup_menu_base_add_action (menu, _("Reboot"), (GCallback)reboot, self);
        cdos_popup_menu_base_add_action (menu, _("Shutdown"), (GCallback)shutdown, self);
        /* {
            gfloat power_min_h, power_nat_h;
            gfloat menu_min_h, menu_nat_h;
            clutter_actor_get_preferred_height (self->power_button, -1, &power_min_h, &power_nat_h);
            clutter_actor_get_preferred_height ((ClutterActor *)self->menu, -1, &menu_min_h, &menu_nat_h);

            cdos_popup_menu_set_arrow_alignment (self->menu, 1.0 - power_nat_h / 2.0 / menu_nat_h);
        } */

        self->dialog = cdos_message_dialog_new_with_buttons(_("Log out"),
                                                              NULL,
                                                              NULL,
                                                              NULL);
        _add_actor (self, self->dialog);
        clutter_actor_hide ((ClutterActor *)self->dialog);
    }
    cdos_popup_menu_base_toggle ((CdosPopupMenuBase *)self->menu);
}

static void
on_switch_user_clicked (StButton *btn,
                        gint      button,
                        CdosScreenSaver *self)
{
    if (button == 1)
    {
    	self->auto_unlock = TRUE;
        cdos_util_spawn_command_line ("dm-tool switch-to-greeter"); 
    }
}

static void
on_cancel_clicked (StButton *btn,
                   gint      button,
                   CdosScreenSaver *self)
{
    if (self->proxy)
    {
        self->state = VERIFY_END;
        g_clear_pointer (&self->cached_password, g_free);
        g_dbus_proxy_call (self->proxy,
                           "Cancel",
                           g_variant_new ("(b)", FALSE),
                           G_DBUS_CALL_FLAGS_NONE,
                           -1,
                           NULL,
                           (GAsyncReadyCallback) cancel_done,
                           g_object_ref (self));
    }
    g_clear_object (&self->fp_proxy);

    if (self->contents_state == CS_SHOWN)
    {
        self->contents_state = CS_HIDING;

        /* ClutterColor color = {0, 0, 0, 90};
        cdos_transition_simple (self->mask_actor,
                                CLUTTER_EASE_IN,
                                250,
                                "background-color", &color,
                                NULL); */
        clutter_actor_set_opacity (self->contents, 255);
        ClutterTransition *transition = cdos_transition_simple (self->contents,
                                                                CLUTTER_EASE_IN,
                                                                250,
                                                                "opacity", 0,
                                                                NULL);
        g_signal_connect (transition, "completed", G_CALLBACK (on_contents_hidden), self);

        /* date, time label */
        show_calendar (self, TRUE);
    }
}

static void
on_unlock_clicked (StButton *btn,
                   gint      button,
                   CdosScreenSaver *self)
{
    ActUserPasswordMode password_mode;

    if (self->skip_unlock)
    {
        self->skip_unlock = FALSE;
        st_button_set_label ((StButton *)self->unlock_button, _("Unlock"));
        if (self->verify_success)
        {
            verification_complete (self);
            return;
        }
        return;
    }

    password_mode = act_user_get_password_mode (self->user);

    const gchar *password = st_entry_get_text ((StEntry *)self->prompt_entry);
    g_clear_pointer (&self->cached_password, g_free);
    if (password_mode != ACT_USER_PASSWORD_MODE_NONE &&
        (!password || password[0] == '\0'))
    {
        st_widget_add_style_pseudo_class ((StWidget *)self->prompt_entry, "warning");
        if (!is_cdrom ())
            return;
    }
    self->cached_password = g_strdup (password);
    if (self->state == VERIFY_END)
    {
        cs_unlock_screen (self);
    }
    else if (self->state != VERIFYING)
    {
        answer_query (self);
    }
}

static gboolean
on_prompt_key_released (ClutterActor *entry,
                        ClutterKeyEvent *event,
                        CdosScreenSaver *self)
{
    guint key = clutter_event_get_key_symbol ((ClutterEvent *)event);

    gboolean is_enter = (key == CLUTTER_KEY_ISO_Enter ||
                         key == CLUTTER_KEY_Return ||
                         key == CLUTTER_KEY_KP_Enter);

    if (is_enter)
    {
        on_unlock_clicked (NULL, 0, self);
        return TRUE;
    }
    return FALSE;
}

static void
on_prompt_text_changed (ClutterText *clutter_text,
                        CdosScreenSaver *self)
{
    StWidget *widget = ST_WIDGET (self->prompt_entry);
    if (clutter_text_get_text (clutter_text))
    {
        st_widget_remove_style_pseudo_class (widget, "warning");
    }
    if (self->idle_watch_id)
    {
        st_label_set_text ((StLabel *)self->message_label, "");
    }
}

static void
on_user_changed (ActUser *user,
                 CdosScreenSaver *self)
{
    const char *icon_file = act_user_get_icon_file (self->user);
    if (icon_file && g_file_test (icon_file, G_FILE_TEST_EXISTS))
    {
        st_bin_set_child ((StBin *)self->user_icon, NULL);
        gchar *style = NULL;
        style = g_strconcat ("background-image:url(\"", icon_file, "\");", NULL);
        st_widget_set_style ((StWidget *)self->user_icon, style);
        g_free (style);
    }
    else
    {
        st_widget_set_style ((StWidget *)self->user_icon, NULL);
        ClutterActor *icon = g_object_new (ST_TYPE_ICON,
                                           "icon-size", 144,
                                           "icon-name", "avatar-default-symbolic",
                                           NULL);
        st_bin_set_child ((StBin *)self->user_icon, icon);
    }
}

/*
 * TODO
 * 鼠标按下并移动时渐变动画
 */
static gboolean
on_gesture_begin (ClutterGestureAction *gesture,
                  ClutterActor *actor,
                  CdosScreenSaver *self)
{
    if (self->contents_state == CS_HIDE)
        return TRUE;
    return FALSE;
}

static gboolean
on_gesture_progress (ClutterGestureAction *gesture,
                     ClutterActor *actor,
                     CdosScreenSaver *self)
{
    return FALSE;
}

static void
on_gesture_end (ClutterGestureAction *gesture,
                ClutterActor *actor,
                CdosScreenSaver *self)
{

}

static void
on_settings_changed (GSettings       *settings,
                     gpointer         key,
                     CdosScreenSaver *self)
{
    char *msg = g_settings_get_string (self->settings, "default-message");
    st_label_set_text ((StLabel *)self->motto_label, msg);
}

static void
entry_on_primary_icon_clicked (StEntry *entry, CdosScreenSaver *self)
{
    ClutterText *clutter_text;
    gunichar pw_char;
    clutter_text = CLUTTER_TEXT (st_entry_get_clutter_text (entry));
    pw_char = clutter_text_get_password_char (clutter_text);

    if (pw_char != 0)
    {
        clutter_text_set_password_char (clutter_text, 0);
        st_icon_set_icon_name (ST_ICON (self->entry_primary_icon), "password-show");
    } else {
        clutter_text_set_password_char (clutter_text, 0x25cf);
        st_icon_set_icon_name (ST_ICON (self->entry_primary_icon), "password-hide");
    }
}

static void 
entry_on_secondary_icon_clicked (StEntry *entry, CdosScreenSaver *self)
{
    on_unlock_clicked (NULL, 0, self);
}

static void
entry_on_key_focus_in (ClutterActor *actor, CdosScreenSaver *self)
{
    st_entry_set_text ((StEntry *)self->prompt_entry, NULL);
}

static gboolean 
should_show_switch_user (void)
{
    ActUserManager *act_manager = act_user_manager_get_default ();
    GSList *user_list = act_user_manager_list_users (act_manager);
    guint len = g_slist_length (user_list);
    g_slist_free (user_list);
    return len > 1 ? TRUE : FALSE;
}

static void
users_on_changed (ActUserManager *gobject,
               ActUser        *user,
               gpointer        user_data)
{
    CdosScreenSaver *self = CDOS_SCREEN_SAVER (user_data);
    if (can_switch_user() && should_show_switch_user())
    {
        clutter_actor_show (self->switch_user_button);
    }
    else
    {
        clutter_actor_hide (self->switch_user_button);
    }
}

static void
init_ui (CdosScreenSaver *self)
{
    ClutterText *clutter_text, *prompt_clutter_text;
    ClutterActor *actor;
    actor = CLUTTER_ACTOR (self);
    ClutterColor color = {0, 0, 1, 1};
    clutter_actor_set_background_color (actor, &color);

    self->background = clutter_actor_new ();
    self->background_manager =
        cdos_background_manager_new (self->background, FALSE, FALSE, "org.cdos.desktop.background.screensaver");

    cdos_background_manager_hide_register_watermark (self->background_manager);

    clutter_actor_add_child (actor, self->background);

    self->layout = cdos_layout_manager_get_default ();
    self->monitor = cdos_layout_manager_get_index ();

    self->mask_actor = clutter_actor_new ();
    clutter_actor_add_child (actor, self->mask_actor);
    ClutterColor mask_color = {0, 0, 0, 90};
    clutter_actor_set_background_color (self->mask_actor, &mask_color);

    self->contents = g_object_new (ST_TYPE_BOX_LAYOUT, "style-class", "cs-contents", "vertical", TRUE, NULL);
    clutter_actor_add_child (actor, self->contents);

    /*
    if (!meta_is_s3_graphics ())
    {
        self->effect = meta_blur_effect_new (5);
        clutter_actor_add_effect (self->contents, self->effect);
    }
    */

    self->user_icon      = g_object_new (ST_TYPE_BIN,
                                         "style-class", "cs-user-icon",
                                         NULL);
    self->username_label  = (ClutterActor *)st_label_new (NULL);
    self->text_info_label = (ClutterActor *)st_label_new (NULL);
    self->prompt_entry    = (ClutterActor *)st_entry_new (NULL);
    self->message_label   = (ClutterActor *)st_label_new ("");

    self->power_button   = (ClutterActor *)st_button_new ();
    ClutterActor *power_icon = (ClutterActor *)g_object_new (ST_TYPE_ICON,
                                                             "icon-name", "found-menu-power",
                                                             "icon-size", 16,
                                                             NULL);
    st_bin_set_child ((StBin *)self->power_button, power_icon);

    self->switch_user_button = (ClutterActor *)st_button_new ();
    ClutterActor *swtch_user_icon = (ClutterActor *)g_object_new (ST_TYPE_ICON,
                                                             "icon-name", "system-switch-user",
                                                             "icon-size", 16,
                                                             NULL);
    st_bin_set_child ((StBin *)self->switch_user_button, swtch_user_icon);

    self->unlock_button   = (ClutterActor *)st_button_new_with_label (_("Unlock"));
    self->user_changed_id = g_signal_connect (self->user, "changed", G_CALLBACK(on_user_changed), self);
    on_user_changed (self->user, self);

    const char *realname = act_user_get_real_name (self->user);
    int realname_length = 0, username_length = 0;
    if (realname)
        realname_length = strlen (realname);
    username_length = strlen (self->username);
    const char *name = realname;
    if (realname_length > 16 && realname_length > username_length)
        name = self->username;
    st_label_set_text ((StLabel *)self->username_label, name);
    st_widget_set_style_class_name ((StWidget *)self->username_label, "cs-user-label");
    clutter_actor_set_x_expand (self->user_icon, TRUE);
    clutter_actor_set_x_align (self->user_icon, CLUTTER_ACTOR_ALIGN_CENTER);
    clutter_actor_set_y_align (self->user_icon, CLUTTER_ACTOR_ALIGN_START);
    clutter_actor_set_x_expand (self->username_label, TRUE);
    clutter_actor_set_x_align (self->username_label, CLUTTER_ACTOR_ALIGN_CENTER);
    clutter_actor_set_y_align (self->username_label, CLUTTER_ACTOR_ALIGN_START);

    ClutterActor *userbox = g_object_new (ST_TYPE_BOX_LAYOUT,
                                          "style-class", "cs-user-box",
                                          "x-expand", TRUE,
                                          "vertical", TRUE,
                                          NULL);
    clutter_actor_add_child (userbox, self->user_icon);
    clutter_actor_add_child (userbox, self->username_label);

    clutter_actor_set_x_align (self->message_label, CLUTTER_ACTOR_ALIGN_CENTER);
    st_widget_set_style_class_name ((StWidget *)self->message_label, "cs-message-label");
    clutter_text = (ClutterText *)st_label_get_clutter_text ((StLabel *)self->message_label);
    clutter_text_set_line_wrap (clutter_text, TRUE);
    clutter_text_set_ellipsize (clutter_text, PANGO_ELLIPSIZE_NONE);

    clutter_actor_set_x_expand (self->prompt_entry, TRUE);
    clutter_actor_set_x_align (self->prompt_entry, CLUTTER_ACTOR_ALIGN_FILL);
    st_widget_add_style_class_name ((StWidget *)self->prompt_entry, "cs-prompt-entry");
    prompt_clutter_text = (ClutterText *)st_entry_get_clutter_text ((StEntry *)self->prompt_entry);
    clutter_text_set_password_char (prompt_clutter_text, 0x25cf);
    st_entry_set_input_purpose ((StEntry *)self->prompt_entry, CLUTTER_INPUT_CONTENT_PURPOSE_PASSWORD);
    clutter_text_set_max_length (prompt_clutter_text, 24);

    StIcon *primary_icon = ST_ICON (st_icon_new ());
    st_icon_set_icon_size (primary_icon, 16); 
    st_icon_set_icon_name (primary_icon, "password-hide"); 
    st_entry_set_primary_icon (ST_ENTRY (self->prompt_entry), (ClutterActor *)primary_icon);
    st_widget_set_style_class_name ((StWidget *)primary_icon, "cs-prompt-primary-icon");
    st_widget_set_track_hover ((StWidget *)primary_icon, TRUE);
    self->entry_primary_icon = ST_WIDGET (primary_icon);

    StIcon *secondary_icon = ST_ICON (st_icon_new ());
    st_icon_set_icon_size (secondary_icon, 16); 
    st_icon_set_icon_name (secondary_icon, "go-enter"); 
    st_entry_set_secondary_icon (ST_ENTRY (self->prompt_entry), (ClutterActor *)secondary_icon);
    st_widget_set_style_class_name ((StWidget *)secondary_icon, "cs-prompt-secondary-icon");
    st_widget_set_track_hover ((StWidget *)secondary_icon, TRUE);

    clutter_actor_set_x_expand (self->text_info_label, TRUE);
    clutter_actor_set_x_align (self->text_info_label, CLUTTER_ACTOR_ALIGN_CENTER);
    st_widget_set_style_class_name ((StWidget *)self->text_info_label, "cs-text-info-label");
    clutter_text = (ClutterText *)st_label_get_clutter_text ((StLabel *)self->text_info_label);
    clutter_text_set_line_wrap (clutter_text, TRUE);
    clutter_text_set_ellipsize (clutter_text, PANGO_ELLIPSIZE_NONE);

    clutter_actor_set_x_align (self->power_button, CLUTTER_ACTOR_ALIGN_START);
    clutter_actor_set_x_align (self->switch_user_button, CLUTTER_ACTOR_ALIGN_START);
    clutter_actor_set_x_align (self->unlock_button, CLUTTER_ACTOR_ALIGN_END);

    /* ClutterActor *expander = clutter_actor_new ();
    clutter_actor_set_x_expand (expander, TRUE);
    clutter_actor_set_x_align (expander, CLUTTER_ACTOR_ALIGN_CENTER); */

    self->button_box = g_object_new (ST_TYPE_BOX_LAYOUT,
                                            "style-class", "cs-button-box",
                                            "x-expand", TRUE,
                                            "vertical", FALSE,
                                            NULL);

    clutter_actor_add_child (self->button_box, self->switch_user_button);
    clutter_actor_add_child (self->button_box, self->power_button);
    //clutter_actor_add_child (self->button_box, expander);
    clutter_actor_add_child (self->button_box, self->unlock_button);

    st_widget_add_style_class_name ((StWidget *)self->power_button, "cs-power-button");
    st_widget_add_style_class_name ((StWidget *)self->switch_user_button, "cs-switch-user-button");
    st_widget_add_style_class_name ((StWidget *)self->unlock_button, "unlock-button");

    clutter_actor_set_y_align (self->message_label, CLUTTER_ACTOR_ALIGN_START);
    clutter_actor_set_y_align (self->text_info_label, CLUTTER_ACTOR_ALIGN_START);
    clutter_actor_set_y_align (self->prompt_entry, CLUTTER_ACTOR_ALIGN_START);

    clutter_actor_add_child (self->contents, userbox);
    clutter_actor_add_child (self->contents, self->message_label);
    clutter_actor_add_child (self->contents, self->text_info_label);
    clutter_actor_add_child (self->contents, self->prompt_entry);

    clutter_actor_add_child (actor, self->button_box);
    clutter_actor_show (self->button_box);

    clutter_actor_hide (self->unlock_button);

    clutter_actor_hide (self->text_info_label);
    clutter_actor_hide (self->prompt_entry);

    g_signal_connect (self->power_button, "clicked", G_CALLBACK (on_power_clicked), self);
    g_signal_connect (self->switch_user_button, "clicked", G_CALLBACK (on_switch_user_clicked), self);
    g_signal_connect (self->unlock_button, "clicked", G_CALLBACK (on_unlock_clicked), self);
    g_signal_connect (prompt_clutter_text, "key-release-event", G_CALLBACK (on_prompt_key_released), self);
    g_signal_connect (prompt_clutter_text, "text-changed", G_CALLBACK (on_prompt_text_changed), self);
    g_signal_connect (prompt_clutter_text, "key-focus-in", G_CALLBACK (entry_on_key_focus_in), self);
    g_signal_connect (self->prompt_entry, 
                     "primary-icon-clicked", 
                     G_CALLBACK (entry_on_primary_icon_clicked), 
                     self);
    g_signal_connect (self->prompt_entry, 
                     "secondary-icon-clicked", 
                     G_CALLBACK (entry_on_secondary_icon_clicked), 
                     self);

    ActUserManager *act_manager = act_user_manager_get_default ();
    g_signal_connect (act_manager, 
                      "user-added", 
                      G_CALLBACK (users_on_changed), 
                      self);
    g_signal_connect (act_manager, 
                      "user-removed",
                      G_CALLBACK (users_on_changed), 
                      self);
    users_on_changed (act_manager, NULL, self);

    ClutterAction *gesture = clutter_gesture_action_new ();
    clutter_actor_add_action (actor, gesture);
    g_signal_connect (gesture, "gesture-begin", G_CALLBACK (on_gesture_begin), self);
    g_signal_connect (gesture, "gesture-progress", G_CALLBACK (on_gesture_progress), self);
    g_signal_connect (gesture, "gesture-cancel", G_CALLBACK (on_gesture_end), self);
    g_signal_connect (gesture, "gesture-end", G_CALLBACK (on_gesture_end), self);

    clutter_actor_hide (self->contents);

    self->calendar = g_object_new (ST_TYPE_WIDGET, "style-class", "cs-calendar", NULL);
    ClutterLayoutManager *vlayout1 = clutter_box_layout_new ();
    clutter_box_layout_set_orientation (CLUTTER_BOX_LAYOUT (vlayout1), CLUTTER_ORIENTATION_VERTICAL);
    clutter_actor_set_layout_manager (self->calendar, vlayout1);

    self->time_label = g_object_new (ST_TYPE_LABEL, "style-class", "cs-time-label",
                                     NULL);
    self->date_label = g_object_new (ST_TYPE_LABEL, "style-class", "cs-date-label",
                                     NULL);
    self->lunar_label = g_object_new (ST_TYPE_LABEL, "style-class", "cs-lunar-label",
                                     NULL);
    self->motto_label = g_object_new (ST_TYPE_LABEL, "style-class", "cs-motto-label", NULL);

    clutter_actor_add_child (self->calendar, self->time_label);
    clutter_actor_add_child (self->calendar, self->date_label);
    clutter_actor_add_child (self->calendar, self->lunar_label);
    clutter_actor_add_child (self->calendar, self->motto_label);

    clutter_actor_hide (self->lunar_label);
    clutter_actor_hide (self->motto_label);

    g_signal_connect (self->settings, "changed", G_CALLBACK(on_settings_changed), self);
    on_settings_changed (NULL, NULL, self);

    clutter_actor_add_child (actor, self->calendar);
    clutter_actor_set_child_above_sibling (actor, self->calendar, self->mask_actor);

    const ClutterColor black = { 0, 0, 0, 255 };
    self->protection_overlay = clutter_actor_new ();
    clutter_actor_set_background_color (self->protection_overlay, &black);
    clutter_actor_add_child (actor, self->protection_overlay);
    clutter_actor_hide (self->protection_overlay);
}

static void
user_loaded (ActUser *user,
             GParamSpec *spec,
             CdosScreenSaver *self)
{
    if (act_user_is_loaded (user) && !self->background)
        init_ui (self);
}

static void
on_contents_shown (ClutterTimeline *tml,
                   CdosScreenSaver *self)
{
    self->contents_state = CS_SHOWN;
    g_signal_handlers_disconnect_by_data (tml, self);

    g_source_remove (self->time_update_id);
    self->time_update_id = 0;

    if (!self->idle_monitor)
        self->idle_monitor = meta_idle_monitor_get_core ();
    if (self->idle_watch_id)
        meta_idle_monitor_remove_watch (self->idle_monitor, self->idle_watch_id);
    if (self->prompt_lock_id == 0)
    {
        self->idle_watch_id = meta_idle_monitor_add_idle_watch (self->idle_monitor,
                                                                30 * 1000,
                                                                (MetaIdleMonitorWatchFunc)idle_monitor_cb,
                                                                self,
                                                                NULL);
        //meta_cursor_tracker_set_pointer_visible (meta_cursor_tracker_get_for_display (NULL), TRUE);
        cs_unlock_screen (self);
    }
}

static void
show_password_prompt (CdosScreenSaver *self)
{
    if (!self->contents || self->contents_state != CS_HIDE)
        return;

    self->contents_state = CS_SHOWING;
    hide_calendar (self);
    clutter_actor_set_opacity (self->contents, 0);
    clutter_actor_show (self->contents);
    ClutterTransition *transition = cdos_transition_simple (self->contents,
                                                            CLUTTER_EASE_IN,
                                                            250,
                                                            "opacity", 255,
                                                            NULL);
    g_signal_connect (transition, "completed", G_CALLBACK (on_contents_shown), self);
}

static gboolean
cdos_screen_saver_key_press_event (ClutterActor *actor,
                                   ClutterKeyEvent *event)
{
    guint key = clutter_event_get_key_symbol ((ClutterEvent *)event);
    gboolean is_escape = (key == CLUTTER_KEY_Escape);
    if (is_escape)
    {
        on_cancel_clicked (NULL, 0, (CdosScreenSaver *)actor);
    }
    return TRUE;
}

static void
emulate_key_release_event (ClutterActor *actor,
                           guint key,
                           gboolean is_print)
{
    CdosScreenSaver *self;
    self = CDOS_SCREEN_SAVER (actor);

    gboolean is_enter = (key == CLUTTER_KEY_ISO_Enter ||
                         key == CLUTTER_KEY_Return ||
                         key == CLUTTER_KEY_KP_Enter);

    if (is_enter || is_print)
    {
        if (self->contents_state == CS_HIDE)
        {
            if (user_in_nopasswdlogin_group(self->username))
            { //添加免密登录，跳过显示密码输入框
                cs_unlock_screen(self);
            }
            else 
                show_password_prompt (self);
        }
        else if (is_enter)
        {
            on_unlock_clicked (NULL, 1, self);
        }
    }
}

static gboolean
cdos_screen_saver_key_release_event (ClutterActor *actor,
                                     ClutterKeyEvent *event)
{
    ClutterInputDevice *device;
    ClutterModifierType modifier;

    device = clutter_event_get_device ((ClutterEvent *)event);
    if (!device)
        return FALSE;

    modifier = clutter_input_device_get_modifier_state (device);

    if (modifier &
        (CLUTTER_SHIFT_MASK |
         CLUTTER_LOCK_MASK |
         CLUTTER_CONTROL_MASK |
         CLUTTER_MOD1_MASK |
         CLUTTER_MOD2_MASK |
         CLUTTER_MOD3_MASK |
         CLUTTER_MOD4_MASK |
         CLUTTER_MOD5_MASK |
         CLUTTER_SUPER_MASK |
         CLUTTER_META_MASK))
    {
        return FALSE;
    }

    guint key = clutter_event_get_key_symbol ((ClutterEvent *)event);
    gunichar unichar = clutter_event_get_key_unicode ((ClutterEvent *)event);

    gboolean is_print =  g_unichar_isprint (unichar);
    emulate_key_release_event (actor, key, is_print);

    return TRUE;
}

static gboolean
cdos_screen_saver_button_release_event (ClutterActor *actor,
                                        ClutterButtonEvent *event)
{
    CdosScreenSaver *self = CDOS_SCREEN_SAVER (actor);
    if (self->contents_state != CS_HIDE)
        return TRUE;

    emulate_key_release_event (actor, CLUTTER_KEY_KP_Enter, FALSE);
    return TRUE;
}

static void
cdos_screen_saver_get_preferred_width (ClutterActor *actor,
                                       gfloat for_height,
                                       gfloat   *min_width,
                                       gfloat   *nat_width)
{
    CdosScreenSaver *self = CDOS_SCREEN_SAVER (actor);
    gfloat width = clutter_actor_get_width (self->stage);

    *min_width = width;
    *nat_width = width;
}

static void
cdos_screen_saver_get_preferred_height (ClutterActor *actor,
                                        gfloat for_width,
                                        gfloat   *min_height,
                                        gfloat   *nat_height)
{
    CdosScreenSaver *self = CDOS_SCREEN_SAVER (actor);
    gfloat height = clutter_actor_get_height (self->stage);

    *min_height = height;
    *nat_height = height;
}

static void
cdos_screen_saver_allocate (ClutterActor *actor,
                            const ClutterActorBox *box,
                            ClutterAllocationFlags flags)
{
    CdosScreenSaver *self = CDOS_SCREEN_SAVER (actor);
    gfloat min_width, nat_width, min_height, nat_height;
    MetaRectangle geometry;

    CLUTTER_ACTOR_CLASS (cdos_screen_saver_parent_class)->allocate (actor, box, flags);

    self->monitor = cdos_layout_manager_get_index ();
    meta_display_get_monitor_geometry (cdos_global_get_display (self->global),
                                       self->monitor,
                                       &geometry);
    ClutterActorBox child_box;

    if (self->protection_overlay && self->protect_active)
    {
        ClutterActorBox stage_box;
        clutter_actor_get_allocation_box (self->stage, &stage_box);
        clutter_actor_allocate (self->protection_overlay, &stage_box, flags);
    }

    if (self->mask_actor)
    {
        ClutterActorBox stage_box;
        clutter_actor_get_allocation_box (self->stage, &stage_box);
        child_box.x1 = stage_box.x1;
        child_box.y1 = stage_box.y1;
        child_box.x2 = stage_box.x2;
        child_box.y2 = stage_box.y2;
        clutter_actor_allocate (self->mask_actor, &child_box, flags);
    }
    if (self->contents && self->contents_state != CS_HIDE)
    {
        clutter_actor_get_preferred_size (self->contents, &min_width, &min_height, &nat_width, &nat_height);
        child_box.x1 = (int)(geometry.x + (geometry.width - nat_width) * 0.5);
        child_box.y1 = (int)(geometry.y + (geometry.height - nat_height) * 0.5);
        child_box.x2 = child_box.x1 + nat_width;
        child_box.y2 = child_box.y1 + nat_height;
        clutter_actor_allocate (self->contents, &child_box, flags);
    }
    if (self->dialog && clutter_actor_is_visible ((ClutterActor *)self->dialog))
    {
        clutter_actor_get_preferred_size ((ClutterActor *)self->dialog, &min_width, &min_height, &nat_width, &nat_height);
        child_box.x1 = (int)(geometry.x + (geometry.width - nat_width) * 0.5);
        child_box.y1 = (int)(geometry.y + (geometry.height - nat_height) * 0.5);
        child_box.x2 = child_box.x1 + nat_width + 0.5;
        child_box.y2 = child_box.y1 + nat_height + 0.5;
        clutter_actor_allocate ((ClutterActor *)self->dialog, &child_box, flags);
    }
    if (self->button_box && clutter_actor_is_visible ((ClutterActor *)self->button_box))
    {
        clutter_actor_get_preferred_size (self->button_box, &min_width, &min_height, &nat_width, &nat_height);
        child_box.x1 = (int)(geometry.x + geometry.width - nat_width - 100);
        child_box.y1 = (int)(geometry.y + geometry.height - nat_height - 100);
        child_box.x2 = child_box.x1 + nat_width;
        child_box.y2 = child_box.y1 + nat_height;
        clutter_actor_allocate (self->button_box, &child_box, flags);
    }
    
}

static void
cdos_screen_saver_dispose (GObject *gobject)
{
    CdosScreenSaver *self = CDOS_SCREEN_SAVER (gobject);
    ActUserManager *act_manager = act_user_manager_get_default ();
    g_signal_handlers_disconnect_by_data (act_manager, self);

    disarm_protection_events (self);
    g_clear_handle_id (&self->bus_owner_id, g_bus_unown_name);
    if (self->bus_registration_id)
    {
        g_dbus_connection_unregister_object (self->connection, self->bus_registration_id);
        self->bus_registration_id = 0;
    }
    g_clear_pointer (&self->dbus_node_info, g_dbus_node_info_unref);
    g_clear_object (&self->connection);
    g_clear_object (&self->system_connection);

    g_clear_object (&self->proxy);
    g_clear_object (&self->session_proxy);
    g_clear_object (&self->user);
    g_clear_pointer (&self->cached_password, g_free);
    g_clear_pointer (&self->cached_clipboard, g_free);
    g_clear_pointer (&self->username, g_free);
    g_clear_pointer (&self->service, g_free);
    g_clear_object (&self->account_locktime);
    remove_idle_monitor (self);

    G_OBJECT_CLASS (cdos_screen_saver_parent_class)->dispose(gobject);
}

static void
cdos_screen_saver_finalize (GObject *gobject)
{
    if (global_screensaver)
        global_screensaver = NULL;
    G_OBJECT_CLASS (cdos_screen_saver_parent_class)->finalize(gobject);
}

static void
cdos_screen_saver_class_init (CdosScreenSaverClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    ClutterActorClass *actor_class = CLUTTER_ACTOR_CLASS (klass);

    gobject_class->finalize = cdos_screen_saver_finalize;
    gobject_class->dispose = cdos_screen_saver_dispose;

    actor_class->get_preferred_width = cdos_screen_saver_get_preferred_width;
    actor_class->get_preferred_height = cdos_screen_saver_get_preferred_height;
    actor_class->allocate = cdos_screen_saver_allocate;
    actor_class->key_release_event = cdos_screen_saver_key_release_event;
    actor_class->key_press_event = cdos_screen_saver_key_press_event;
    actor_class->button_release_event = cdos_screen_saver_button_release_event;

    signals[ACTIVE_CHANGED] = g_signal_new ("active-changed",
                                            CDOS_TYPE_SCREEN_SAVER,
                                            G_SIGNAL_RUN_LAST,
                                            0,
                                            NULL,
                                            NULL,
                                            NULL,
                                            G_TYPE_NONE,
                                            1,
                                            G_TYPE_BOOLEAN);
    signals[PROTECT_ACTIVE_CHANGED] =
        g_signal_new ("protect-active-changed", G_TYPE_FROM_CLASS (klass),
                      G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                      G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
}

/*
 * CoglFrameInfo
 * CoglFrameEvent
 **/
/*
static void
on_stage_presented (CdosScreenSaver *self)
{
    struct timespec ts;
    clock_gettime (CLOCK_REALTIME, &ts);
    g_message ("%lu on_stage_presented", ts.tv_sec);
}
*/

static void
session_manager_on_properties_changed (GDBusProxy *proxy,
                                    GVariant   *changed_properties,
                                    GStrv       invalidated_properties,
                                    gpointer    user_data)
{
    CdosScreenSaver *self = CDOS_SCREEN_SAVER (user_data);
    GVariantIter iter;
    GVariant *value;
    gchar *key;

    g_variant_iter_init (&iter, changed_properties);
    while (g_variant_iter_loop (&iter, "{sv}", &key, &value))
    {
        if (g_strcmp0 (key, "SessionIsActive") == 0 && self->auto_unlock)
        {
            gboolean is_active = g_variant_get_boolean (value);
            if (is_active && self->is_active)
            {
                verification_complete (self); 
            }
            return;
        }
    }
}

static void
cdos_screen_saver_init (CdosScreenSaver *self)
{
    GError *error = NULL;
    self->is_active = FALSE;
    self->screen_request = SCREEN_REQUEST_NONE;
    self->proxy = NULL;
    self->watch_id = 0;

    self->username = g_strdup (g_get_user_name ());
    self->account_locktime = g_dbus_proxy_new_for_bus_sync (G_BUS_TYPE_SYSTEM,
                                                            G_DBUS_PROXY_FLAGS_NONE,
                                                            NULL,
                                                            SCREEN_LOCK_NAME,
                                                            SCREEN_LOCK_PATH,
                                                            SCREEN_LOCK_INTERFACE,
                                                            NULL,
                                                            NULL);

    int error_time = dbus_get_account_lock_info (self, "getPasswdErrTimes");
    if (error_time < 0)
        error_time = MAX_RETRIES;

    /* if (g_file_test ("/etc/IDAuthStatus", G_FILE_TEST_EXISTS)) */
    if (is_fingerprint_only ())
    {
        g_debug ("use fingerprint");
        self->service = g_strdup ("cdos-screensaver-1");
        self->retry_count = error_time;
    }
    else
    {
        self->service = g_strdup ("cdos-screensaver-mix");
        self->retry_count = error_time;
    }
    self->over_retry = 0;
    GDBusConnection *conn;

    conn = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
    if (conn == NULL)
    {
        g_warning ("%s", error->message);
        g_error_free (error);
        return;
    }

    self->connection = conn;
    self->system_connection = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, &error);

    self->dbus_node_info = g_dbus_node_info_new_for_xml (screensaver_dbus_xml, &error);
    if (NULL == self->dbus_node_info)
    {
        g_warning ("%s", error->message);
        g_error_free (error);
        g_clear_object (&self->connection);
        return;
    }

    self->bus_owner_id = g_bus_own_name (
        G_BUS_TYPE_SESSION, SCREESAVER_DBUS_NAME,
        G_BUS_NAME_OWNER_FLAGS_REPLACE | G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT,
        (GBusAcquiredCallback) on_screensaver_dbus_acquried, NULL, NULL, self, NULL);
    if (!self->bus_owner_id)
    {
        g_warning ("Failed to call g_bus_own_name()");
        g_clear_pointer (&self->dbus_node_info, g_dbus_node_info_unref);
        g_clear_object (&self->connection);
        return;
    }

    self->session_proxy = g_dbus_proxy_new_for_bus_sync (G_BUS_TYPE_SESSION, 
                                                         G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START, 
                                                         NULL, 
                                                         "org.gnome.SessionManager", 
                                                         "/org/gnome/SessionManager",
                                                         "org.gnome.SessionManager", 
                                                         NULL, 
                                                         NULL);
    if (self->session_proxy)
    {
        g_signal_connect (self->session_proxy, 
                          "g-properties-changed", 
                          G_CALLBACK (session_manager_on_properties_changed), 
                          self);
    }

    self->presence = cdos_session_presence_new ();
    g_signal_connect (self->presence, "status-changed", G_CALLBACK (on_presence_status_changed), self);

    ActUserManager *act_manager = act_user_manager_get_default ();
    self->user = g_object_ref (act_user_manager_get_user (act_manager, self->username));

    self->global = cdos_global_get ();
    self->stage = (ClutterActor *)cdos_global_get_stage (self->global);

    //g_signal_connect (self->stage, "presented", G_CALLBACK(on_stage_presented), self);

    g_signal_connect (self->user, "notify::is-loaded", G_CALLBACK (user_loaded), self);

    self->settings = g_settings_new ("org.cdos.desktop.screensaver");

    clutter_actor_hide ((ClutterActor *)self);
    clutter_actor_set_reactive ((ClutterActor *)self, TRUE);
    user_loaded (self->user, NULL, self);
}

CdosScreenSaver *
cdos_screen_saver_new (void)
{
    if (!global_screensaver)
    {
        global_screensaver = g_object_new (CDOS_TYPE_SCREEN_SAVER, NULL);
        g_object_add_weak_pointer ((GObject *)global_screensaver,
                                   (gpointer *)&global_screensaver);
    }
    return global_screensaver;
}

CdosScreenSaver *
cdos_screen_saver_get (void)
{
    return global_screensaver;
}

gboolean
cdos_screen_saver_get_active (void)
{
    CdosScreenSaver *self = cdos_screen_saver_get ();
    return self && (self->is_active || self->protect_active);
}

void
cdos_screen_saver_lock (void)
{
    CdosScreenSaver *self = cdos_screen_saver_get ();
    if (self)
        cs_lock_screen (self);
}

static gboolean 
user_in_nopasswdlogin_group(const char *name) {
    struct group *data;
    int i;
    gboolean usr_in_nopwdlogin_group = FALSE;

    while (0 != (data = getgrent())) { 
        if (0 == strcmp(data->gr_name, "nopasswdlogin")) { 
            i = 0;
            while (data->gr_mem[i]) {
                if (0 == strcmp(name, data->gr_mem[i++])) {
                    usr_in_nopwdlogin_group = TRUE;
                    break;
                }
            }            
            break;
        }
    }
    endgrent ();

    return usr_in_nopwdlogin_group;
}
