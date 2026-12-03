#include <stdlib.h>
#include <grp.h>
#include <locale.h>
#include <pwd.h>
#include <security/pam_appl.h>

#undef G_LOG_DOMAIN
#define G_LOG_DOMAIN "cdos-user-verify"
#include <glib.h>
#include <gio/gio.h>
#include <glib/gi18n.h>
#include <glib-object.h>

static const gchar *introspect_xml =
    "<node name=\"/org/cdos/ScreenSaver/UserVerifier\">"
    "   <interface name=\"org.cdos.ScreenSaver.UserVerifier\">"
    "    <method name=\"BeginVerification\">"
    "      <arg name=\"service_name\" direction=\"in\" type=\"s\"/>"
    "      <arg name=\"username\" direction=\"in\" type=\"s\"/>"
    "    </method>"
    "    <method name=\"AnswerQuery\">"
    "      <arg name=\"service_name\" direction=\"in\" type=\"s\"/>"
    "      <arg name=\"answer\" direction=\"in\" type=\"s\"/>"
    "    </method>"
    "    <method name=\"Cancel\">"
    "    </method>"
    "    <signal name=\"Error\">"
    "      <arg name=\"service_name\" type=\"s\"/>"
    "      <arg name=\"error\" type=\"s\"/>"
    "    </signal>"
    "    <signal name=\"Message\">"
    "      <arg name=\"service_name\" type=\"s\"/>"
    "      <arg name=\"message\" type=\"s\"/>"
    "    </signal>"
    "    <signal name=\"InfoQuery\">"
    "      <arg name=\"service_name\" type=\"s\"/>"
    "      <arg name=\"query\" type=\"s\"/>"
    "    </signal>"
    "    <signal name=\"SecretInfoQuery\">"
    "      <arg name=\"service_name\" type=\"s\"/>"
    "      <arg name=\"query\" type=\"s\"/>"
    "    </signal>"
    "    <signal name=\"VerificationFailed\">"
    "      <arg name=\"service_name\" type=\"s\"/>"
    "      <arg name=\"error\" type=\"s\"/>"
    "    </signal>"
    "    <signal name=\"VerificationComplete\">"
    "      <arg name=\"service_name\" type=\"s\"/>"
    "    </signal>"
    "  </interface>"
    "</node>";

// clang-format off
typedef enum {
    IDLE,
    BUSY
} VerifyStatus;
// clang-format on

typedef struct _CdosUserVerifier
{
    GMainLoop *loop;
    GDBusConnection *connection;
    GDBusNodeInfo *dbus_node_info;
    guint bus_id;

    GThread *verify_thread;
    GMainLoop *verify_loop;
    GCond cond;
    GMutex mutex;

    pam_handle_t *pam_handle;
    char *username;
    gboolean require_password;
    char *service;
    char *answer;

    guint timeout_id;
    guint idle_id;
    VerifyStatus status;
    gboolean wait_timeout;
    gboolean canceled;
} CdosUserVerifier;

static void handle_method_call (GDBusConnection *connection G_GNUC_UNUSED,
                                const gchar *sender,
                                const gchar *object_path G_GNUC_UNUSED,
                                const gchar *interface,
                                const gchar *method,
                                GVariant *parameters,
                                GDBusMethodInvocation *invocation,
                                CdosUserVerifier *self);

static const GDBusInterfaceVTable interface_vtable = {
    (GDBusInterfaceMethodCallFunc)handle_method_call,
    NULL,
    NULL,
};

static char *
convert_to_utf8 (const char *msg)
{
    char *utf8;
    utf8 = g_locale_to_utf8 (msg, -1, NULL, NULL, NULL);
    if (utf8 == NULL)
    {
        char *p, *q;
        utf8 = g_strdup (msg);
        p = utf8;
        while (*p != '\0' && !g_utf8_validate ((const char *)p, -1, (const char **)&q))
        {
            *q = '?';
            p = q + 1;
        }
    }
    return utf8;
}

static gboolean
emit_signal (CdosUserVerifier *self, const gchar *signal, GVariant *parameters)
{
    GError *error = NULL;
    GDBusConnection *conn = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
    if (error)
    {
        g_warning ("get bus error: %s", error->message);
        g_error_free (error);
        return FALSE;
    }
    if (!g_dbus_connection_emit_signal (conn,
                                        NULL,
                                        "/org/cdos/ScreenSaver/UserVerifier",
                                        "org.cdos.ScreenSaver.UserVerifier",
                                        signal,
                                        parameters,
                                        &error))
    {
        g_warning ("emit signal[%s] error: %s", signal, error->message);
        g_error_free (error);
        return FALSE;
    }
    return TRUE;
}

static gboolean
on_wait_timeout (CdosUserVerifier *self)
{
    self->wait_timeout = TRUE;
    return FALSE;
}

static gboolean
cdos_user_verifier_ask_question (CdosUserVerifier *self, const char *msg, gchar **answer)
{
    GVariant *v;

    v = g_variant_new ("(ss)", self->service, msg);
    if (!emit_signal (self, "InfoQuery", v))
    {
        return FALSE;
    }
    self->wait_timeout = FALSE;
    g_timeout_add_seconds (30, (GSourceFunc)on_wait_timeout, self);
    g_mutex_lock (&self->mutex);
    while (!self->answer && !self->wait_timeout && !self->canceled)
    {
        g_cond_wait (&self->cond, &self->mutex);
    }
    g_mutex_unlock (&self->mutex);

    if (answer)
        *answer = g_strdup (self->answer);
    return TRUE;
}

static gboolean
cdos_user_verifier_ask_secret (CdosUserVerifier *self, const char *msg, gchar **answer)
{
    g_message ("%s %lu", __func__, pthread_self ());
    GVariant *v;

    v = g_variant_new ("(ss)", self->service, msg);
    if (!emit_signal (self, "SecretInfoQuery", v))
    {
        // g_variant_unref (v);
        return FALSE;
    }

    self->wait_timeout = FALSE;
    g_timeout_add_seconds (30, (GSourceFunc)on_wait_timeout, self);

    g_mutex_lock (&self->mutex);
    while (!self->answer && !self->wait_timeout && !self->canceled)
    {
        //g_main_context_iteration (g_main_loop_get_context (self->verify_loop), TRUE);
        g_cond_wait (&self->cond, &self->mutex);
    }
    g_mutex_unlock (&self->mutex);

    if (answer)
        *answer = g_strdup (self->answer);

    return TRUE;
}

static gboolean
cdos_user_verifier_send_message (CdosUserVerifier *self, const char *msg)
{
    GVariant *v;

    v = g_variant_new ("(ss)", self->service, msg);
    if (!emit_signal (self, "Message", v))
    {
        // g_variant_unref (v);
        return FALSE;
    }
    return TRUE;
}

static gboolean
cdos_user_verifier_send_error (CdosUserVerifier *self, const char *msg)
{
    GVariant *v;
    v = g_variant_new ("(ss)", self->service, msg);
    if (!emit_signal (self, "Error", v))
    {
        // g_variant_unref (v);
        return FALSE;
    }
    return TRUE;
}

static gboolean
process_pam_message (CdosUserVerifier *self, const struct pam_message *message, gchar **response)
{
    gboolean res;
    char *msg;
    char *answer;

    res = FALSE;
    msg = convert_to_utf8 (message->msg);
    answer = NULL;

    g_message ("%s: msg_style:%d, msg:%s", __func__, message->msg_style, msg);

    switch (message->msg_style)
    {
        case PAM_PROMPT_ECHO_ON:
            res = cdos_user_verifier_ask_question (self, msg, &answer);
            break;
        case PAM_PROMPT_ECHO_OFF:
            res = cdos_user_verifier_ask_secret (self, msg, &answer);
            break;
        case PAM_TEXT_INFO:
            res = cdos_user_verifier_send_message (self, msg);
            break;
        case PAM_ERROR_MSG:
            res = cdos_user_verifier_send_error (self, msg);
            break;
        default:
            break;
    }
    if (response)
    {
        if (answer)
            *response = strndup (answer, PAM_MAX_RESP_SIZE - 1);
        else
            *response = NULL;
    }
    g_free (answer);

    return res;
}

static int
pam_messages_handler (int n_messages,
                      const struct pam_message **messages,
                      struct pam_response **responses,
                      gpointer user_data)
{
    struct pam_response *replies;
    int ret;
    int i;
    CdosUserVerifier *self = user_data;

    ret = PAM_CONV_ERR;

    if (n_messages < 0)
        return ret;
    if (n_messages == 0)
    {
        if (responses)
            *responses = NULL;
        return PAM_SUCCESS;
    }

    replies = (struct pam_response *)calloc (n_messages, sizeof (struct pam_response));

    for (i = 0; i < n_messages; i++)
    {
        gchar *response = NULL;
        if (!process_pam_message (self, messages[i], &response))
        {
            ret = PAM_CONV_ERR;
            goto out;
        }
        replies[i].resp = response;
        replies[i].resp_retcode = PAM_SUCCESS;
    }
    ret = PAM_SUCCESS;
    if (responses)
        *responses = replies;
out:
    if (ret != PAM_SUCCESS)
    {
        for (i = 0; i < n_messages; i++)
        {
            if (replies[i].resp)
                free (replies[i].resp);
        }
        free (replies);
        if (responses)
            *responses = NULL;
        g_warning ("%s: %s", __func__, pam_strerror (self->pam_handle, ret));
    }

    return ret;
}

static int
init_pam (CdosUserVerifier *self)
{
    struct pam_conv pam_conversation;
    int error_code;

    pam_conversation.conv = pam_messages_handler;
    pam_conversation.appdata_ptr = self;

    error_code = pam_start (self->service, self->username, &pam_conversation, &self->pam_handle);
    if (error_code != PAM_SUCCESS)
    {
        g_warning ("pam_start(): %s", pam_strerror (self->pam_handle, error_code));
        return error_code;
    }
    error_code = pam_set_item (self->pam_handle, PAM_TTY, g_getenv ("DISPLAY"));
    if (error_code != PAM_SUCCESS)
        g_warning ("pam_set_item(): %s, DISPLAY: %s", pam_strerror (self->pam_handle, error_code), g_getenv ("DISPLAY"));

    return PAM_SUCCESS;
}

static gboolean
quit_loop (CdosUserVerifier *self)
{
    if (self->status == IDLE)
    {
        g_bus_unown_name (self->bus_id);
        g_main_loop_quit (self->loop);
        exit (0);
        return FALSE;
    }
    return TRUE;
}

static const gchar *
get_pam_error (pam_handle_t *pamh, int retval)
{
    const gchar *error = pam_strerror (pamh, retval);
    return error;
    /*
    switch (retval)
    {
        case PAM_PERM_DENIED:
            return "Permission denied";
            break;
        case PAM_AUTH_ERR:
        case PAM_USER_UNKNOWN:
            return "Authentication failure";
            break;
        case PAM_MAXTRIES:
            return "Reached max retry count";
            break;
        case PAM_ACCT_EXPIRED:
            return "User account has expired";
            break;
        default:
            return "Authentication failure";
            break;
    }
    */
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

static gboolean
idle_authenticate (CdosUserVerifier *self)
{
    int retval, retval2;
    retval = pam_authenticate (self->pam_handle, 0);
    g_debug ("pam_authenticate() retval = %d", retval);

    if (retval == PAM_SUCCESS)
    {
        retval2 = pam_acct_mgmt (self->pam_handle, 0);
/*
#ifdef PAM_AUTHTOKEN_REQD
        if (retval2 == PAM_AUTHTOKEN_REQD)
#else
        if (retval2 == PAM_NEW_AUTHTOK_REQD)
#endif
        {
            retval2 = pam_chauthtok (self->pam_handle, PAM_CHANGE_EXPIRED_AUTHTOK);
        }
#ifdef PAM_CHECK_ACCOUNT_TYPE
        retval = retval2;
#endif
        if ((retval2 = pam_setcred (self->pam_handle, PAM_REINITIALIZE_CRED)) != PAM_SUCCESS)
        {
            g_warning ("pam_setcred(): %s", pam_strerror (self->pam_handle, retval2));
        } */
    }

    if ((retval2 = pam_end (self->pam_handle, retval)) != PAM_SUCCESS)
    {
        g_warning ("pam_end(): %s", pam_strerror (self->pam_handle, retval2));
    }
    if (retval != PAM_SUCCESS)
    {
        const gchar *error;
        if (self->canceled)
            error = "Canceled";
        else if (self->wait_timeout)
            error = "Timeout";
        else
            error = get_pam_error (self->pam_handle, retval);
        emit_signal (self, "VerificationFailed", g_variant_new ("(ss)", self->service, error));
    }
    else
    {
        emit_signal (self, "VerificationComplete", g_variant_new ("(s)", self->service));
    }

    self->pam_handle = NULL;

    self->status = IDLE;
    if (!self->timeout_id)
        self->timeout_id = g_timeout_add_seconds (30, (GSourceFunc)quit_loop, self);

    self->idle_id = 0;

    return FALSE;
}

static void
handle_method_call (GDBusConnection *connection G_GNUC_UNUSED,
                    const gchar *sender,
                    const gchar *object_path G_GNUC_UNUSED,
                    const gchar *interface,
                    const gchar *method,
                    GVariant *parameters,
                    GDBusMethodInvocation *invocation,
                    CdosUserVerifier *self)
{
    g_message ("%s: %s %s", __func__, interface, method);

    self->status = BUSY;

    if (g_strcmp0 (method, "BeginVerification") == 0)
    {
        // g_dbus_method_invocation_return_value (invocation, g_variant_new ("(u)", TRUE));
        gchar *service;
        gchar *username;
        int retval;
        g_variant_get (parameters, "(ss)", &service, &username);
        self->service = g_strdup (service);
        self->username = g_strdup (username);
        g_free (self->answer);
        self->answer = NULL;
        if (user_in_nopasswdlogin_group (self->username))
        {
            emit_signal (self, "VerificationComplete", g_variant_new ("(s)", self->service));
        }
        else
        {
            retval = init_pam (self);
            if (retval != PAM_SUCCESS)
            {
                emit_signal (self, "VerificationFailed", g_variant_new ("(ss)", self->service, get_pam_error (self->pam_handle, retval)));
            }
            else
            {
                if (self->idle_id)
                    g_source_remove (self->idle_id);
                self->idle_id = g_idle_add ((GSourceFunc)idle_authenticate, self);
            }
        }
        g_dbus_method_invocation_return_value (invocation, NULL);
    }
    else if (g_strcmp0 (method, "AnswerQuery") == 0)
    {
        gchar *service;
        gchar *answer;
        g_variant_get (parameters, "(ss)", &service, &answer);
        if (self->answer)
            g_free (self->answer);
        if (answer)
            self->answer = g_strdup (answer);
        else
            self->answer = NULL;

        g_cond_signal (&self->cond);
        g_dbus_method_invocation_return_value (invocation, NULL);
    }
    else if (g_strcmp0 (method, "Cancel") == 0)
    {
        g_dbus_method_invocation_return_value (invocation, NULL);
        self->canceled = TRUE;
        self->status = IDLE;
        quit_loop (self);
    }
}

static void
on_userverifier_dbus_acquried (GDBusConnection *conn, const gchar *name, CdosUserVerifier *self)
{
    GError *error = NULL;
    if (!g_dbus_connection_register_object (conn,
                                            "/org/cdos/ScreenSaver/UserVerifier",
                                            self->dbus_node_info->interfaces[0],
                                            &interface_vtable,
                                            self,
                                            NULL,
                                            &error))
    {
        g_warning ("%s: %s", __func__, error->message);
        g_error_free (error);
        return;
    }
}

static gpointer
verify_thread (CdosUserVerifier *self)
{
    GMainContext *context = g_main_context_new ();
    self->verify_loop = g_main_loop_new (context, FALSE);
    g_main_context_push_thread_default (context);

    GError *error = NULL;

    GDBusConnection *conn;

    conn = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
    if (conn == NULL)
    {
        g_warning ("%s", error->message);
        g_error_free (error);
        return NULL;
    }

    self->connection = conn;
    self->dbus_node_info = g_dbus_node_info_new_for_xml (introspect_xml, &error);
    if (NULL == self->dbus_node_info)
    {
        g_warning ("%s", error->message);
        g_error_free (error);
        g_object_unref (G_OBJECT (conn));
        return NULL;
    }

    self->bus_id = g_bus_own_name (G_BUS_TYPE_SESSION,
                                   "org.cdos.ScreenSaver.UserVerifier",
                                   G_BUS_NAME_OWNER_FLAGS_REPLACE | G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT,
                                   (GBusAcquiredCallback)on_userverifier_dbus_acquried,
                                   NULL,
                                   NULL,
                                   self,
                                   NULL);
    if (!self->bus_id)
    {
        g_warning ("Failed to call g_bus_own_name()");
        g_dbus_node_info_unref (self->dbus_node_info);
        g_object_unref (G_OBJECT (conn));
        return NULL;
    }
    g_main_loop_run (self->verify_loop);
    return NULL;
}

static gboolean
cdos_user_verifier_init (CdosUserVerifier *self)
{
    g_message ("%s %lu", __func__, pthread_self ());

    self->verify_thread = g_thread_new ("verify_thread",
                                        (GThreadFunc)verify_thread,
                                        self);

    g_cond_init (&self->cond);
    g_mutex_init (&self->mutex);

    return TRUE;
}

int
main (int argc, char **argv)
{
    GMainLoop *loop = NULL;
    CdosUserVerifier *user_verifier;

    setlocale (LC_ALL, "");
    loop = g_main_loop_new (NULL, FALSE);
    user_verifier = g_new0 (CdosUserVerifier, 1);
    user_verifier->loop = loop;
    gboolean ret = cdos_user_verifier_init (user_verifier);

    if (ret)
        g_main_loop_run (loop);

    return 0;
}
