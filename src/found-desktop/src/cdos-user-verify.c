#include <gio/gio.h>
#include <grp.h>
#include <locale.h>
#include <security/pam_appl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

#define VERIFIER_NAME "org.cdos.ScreenSaver.UserVerifier"
#define VERIFIER_PATH "/org/cdos/ScreenSaver/UserVerifier"
#define LOGIN_NAME "org.freedesktop.login1"

typedef enum {
    IDLE,
    ACCOUNT_LOCKED,
    AUTHENTICATING,
    WAITING_FOR_ANSWER,
} VerificationState;

typedef struct {
    GMainLoop *loop;
    GDBusConnection *bus;
    pam_handle_t *pam;
    const char *user;
    char *service;
    GThread *dispatch_thread;
    GThread *worker;
    GMutex conversation_lock;
    GCond conversation_ready;
    char *answer;
    gboolean canceled;
    int result;
    VerificationState state;
    gboolean locked;
    guint poll_source;
    guint finished_source;
    guint registration;
} Verifier;

/* These interfaces are provided by libfound-desktop-4. */
GObject *fd_session_get_default(void);
gboolean fd_user_can_support_nopwd_login(const char *user);

static const char interface_xml[] =
    "<node name='" VERIFIER_PATH "'>"
    "<interface name='" VERIFIER_NAME "'>"
    "<method name='RegistVerifyInfo'><arg name='service_name' type='s' direction='in'/>"
    "<arg name='result' type='b' direction='out'/></method>"
    "<method name='BeginVerification'><arg name='result' type='b' direction='out'/></method>"
    "<method name='AnswerQuery'><arg name='answer' type='s' direction='in'/>"
    "<arg name='result' type='b' direction='out'/></method>"
    "<method name='GetAccountLocked'><arg name='locked' type='b' direction='out'/></method>"
    "<method name='Cancel'><arg name='force' type='b' direction='in'/>"
    "<arg name='result' type='b' direction='out'/></method>"
    "<method name='Quit'/>"
    "<signal name='Error'><arg name='error' type='s'/></signal>"
    "<signal name='Message'><arg name='message' type='s'/></signal>"
    "<signal name='InfoQuery'><arg name='query' type='s'/></signal>"
    "<signal name='SecretInfoQuery'><arg name='query' type='s'/></signal>"
    "<signal name='VerificationFailed'><arg name='error' type='s'/></signal>"
    "<signal name='VerificationComplete'/>"
    "<signal name='VerificationAbort'><arg name='canceled' type='b'/></signal>"
    "<signal name='PrepareForSleep'><arg name='sleep' type='b'/></signal>"
    "<signal name='LockStateChanged'><arg name='locked' type='b'/></signal>"
    "</interface></node>";

static gboolean emit_signal(Verifier *verifier, const char *name, GVariant *body)
{
    g_autoptr(GError) error = NULL;
    if (g_dbus_connection_emit_signal(verifier->bus, NULL, VERIFIER_PATH,
                                      VERIFIER_NAME, name, body, &error))
        return TRUE;
    g_warning("Could not emit %s: %s", name, error->message);
    return FALSE;
}

static void clear_answer(char **answer)
{
    if (*answer != NULL) {
        explicit_bzero(*answer, strlen(*answer));
        g_clear_pointer(answer, g_free);
    }
}

static gboolean reply_to_prompt(Verifier *verifier, const char *signal,
                                const char *message, struct pam_response *reply)
{
    gboolean answered = FALSE;
    g_mutex_lock(&verifier->conversation_lock);
    if (!verifier->canceled) {
        verifier->state = WAITING_FOR_ANSWER;
        if (emit_signal(verifier, signal, g_variant_new("(s)", message))) {
            while (!verifier->canceled && verifier->answer == NULL)
                g_cond_wait(&verifier->conversation_ready, &verifier->conversation_lock);
            if (!verifier->canceled) {
                reply->resp = strndup(verifier->answer, 511);
                answered = reply->resp != NULL;
            }
        }
        clear_answer(&verifier->answer);
        verifier->state = AUTHENTICATING;
    }
    g_mutex_unlock(&verifier->conversation_lock);
    return answered;
}

static int converse(int count, const struct pam_message **messages,
                    struct pam_response **responses, void *data)
{
    Verifier *verifier = data;
    *responses = NULL;
    if (count < 0)
        return PAM_CONV_ERR;
    if (count == 0)
        return PAM_SUCCESS;

    struct pam_response *replies = calloc((size_t)count, sizeof *replies);
    if (replies == NULL)
        return PAM_BUF_ERR;

    gboolean complete = TRUE;
    for (int i = 0; i < count && complete; i++) {
        const char *text = messages[i]->msg ? messages[i]->msg : "";
        g_autofree char *message = g_locale_to_utf8(text, -1, NULL, NULL, NULL);
        if (message == NULL) {
            message = g_strdup(text);
            const char *invalid;
            char *cursor = message;
            while (!g_utf8_validate(cursor, -1, &invalid)) {
                *(char *)invalid = '?';
                cursor = (char *)invalid + 1;
            }
        }
        switch (messages[i]->msg_style) {
        case PAM_PROMPT_ECHO_OFF:
        case PAM_PROMPT_ECHO_ON:
            /* Account checks may produce messages, but only authentication has a
             * worker to wait for the UI while the bus keeps dispatching. */
            complete = g_thread_self() != verifier->dispatch_thread &&
                reply_to_prompt(verifier, messages[i]->msg_style == PAM_PROMPT_ECHO_OFF ?
                                "SecretInfoQuery" : "InfoQuery", message, &replies[i]);
            break;
        case PAM_ERROR_MSG:
        case PAM_TEXT_INFO:
            g_mutex_lock(&verifier->conversation_lock);
            complete = verifier->canceled ||
                emit_signal(verifier, "Message", g_variant_new("(s)", message));
            g_mutex_unlock(&verifier->conversation_lock);
            break;
        default:
            complete = FALSE;
            break;
        }
    }

    g_mutex_lock(&verifier->conversation_lock);
    complete = complete && !verifier->canceled;
    g_mutex_unlock(&verifier->conversation_lock);
    if (complete) {
        *responses = replies;
        return PAM_SUCCESS;
    }
    for (int i = 0; i < count; i++) {
        if (replies[i].resp != NULL) {
            explicit_bzero(replies[i].resp, strlen(replies[i].resp));
            free(replies[i].resp);
        }
    }
    free(replies);
    return PAM_CONV_ERR;
}

static int start_pam(Verifier *verifier)
{
    const struct pam_conv conversation = {converse, verifier};
    int status = pam_start(verifier->service, verifier->user, &conversation, &verifier->pam);
    if (status == PAM_SUCCESS) {
        int tty_status = pam_set_item(verifier->pam, PAM_TTY, g_getenv("DISPLAY"));
        if (tty_status != PAM_SUCCESS)
            g_warning("Could not set PAM_TTY: %s", pam_strerror(verifier->pam, tty_status));
    }
    return status;
}

static gboolean end_pam(Verifier *verifier, int status)
{
    if (verifier->pam == NULL)
        return TRUE;
    pam_handle_t *pam = g_steal_pointer(&verifier->pam);
    return pam_end(pam, status) == PAM_SUCCESS;
}

static void set_locked(Verifier *verifier, gboolean locked, gboolean announce)
{
    if (verifier->locked != locked || announce)
        emit_signal(verifier, "LockStateChanged", g_variant_new("(b)", locked));
    verifier->locked = locked;
    verifier->state = locked ? ACCOUNT_LOCKED : IDLE;
}

static void check_account(Verifier *verifier)
{
    if (verifier->worker != NULL)
        return;
    if (verifier->pam == NULL && start_pam(verifier) != PAM_SUCCESS)
        return;
    int status = pam_acct_mgmt(verifier->pam, 0);
    set_locked(verifier, status == PAM_MAXTRIES, FALSE);
    if (!verifier->locked)
        end_pam(verifier, status);
}

static gboolean poll_account(gpointer data)
{
    Verifier *verifier = data;
    check_account(verifier);
    if (!verifier->locked)
        verifier->poll_source = 0;
    return verifier->locked;
}

static void stop_account_poll(Verifier *verifier)
{
    if (verifier->poll_source == 0)
        return;
    GSource *source = g_main_context_find_source_by_id(g_main_loop_get_context(verifier->loop),
                                                       verifier->poll_source);
    if (source != NULL)
        g_source_destroy(source);
    verifier->poll_source = 0;
}

static void start_account_poll(Verifier *verifier)
{
    stop_account_poll(verifier);
    if (!verifier->locked)
        return;
    GSource *source = g_timeout_source_new_seconds(1);
    g_source_set_callback(source, poll_account, verifier, NULL);
    verifier->poll_source = g_source_attach(source, g_main_loop_get_context(verifier->loop));
    g_source_unref(source);
}

static gboolean verification_finished(gpointer data)
{
    Verifier *verifier = data;
    g_thread_join(g_steal_pointer(&verifier->worker));
    verifier->finished_source = 0;
    int status = verifier->result;
    gboolean canceled = verifier->canceled;
    verifier->canceled = FALSE;
    verifier->state = IDLE;
    if (status == PAM_MAXTRIES && !canceled) {
        set_locked(verifier, TRUE, TRUE);
        start_account_poll(verifier);
        return G_SOURCE_REMOVE;
    }
    if (status == PAM_ABORT)
        emit_signal(verifier, "VerificationAbort", g_variant_new("(b)", canceled));
    else if (status != PAM_SUCCESS)
        emit_signal(verifier, "VerificationFailed",
                    g_variant_new("(s)", pam_strerror(verifier->pam, status)));
    else if (!canceled)
        emit_signal(verifier, "VerificationComplete", NULL);
    end_pam(verifier, status);
    return G_SOURCE_REMOVE;
}

static gpointer verify_password(gpointer data)
{
    Verifier *verifier = data;
    /* The dispatch thread publishes the worker before PAM can call back. */
    g_mutex_lock(&verifier->conversation_lock);
    g_mutex_unlock(&verifier->conversation_lock);
    verifier->result = pam_authenticate(verifier->pam, 0);
    GSource *source = g_idle_source_new();
    g_source_set_callback(source, verification_finished, verifier, NULL);
    verifier->finished_source = g_source_attach(source, g_main_loop_get_context(verifier->loop));
    g_source_unref(source);
    return NULL;
}

static gboolean permits_passwordless_login(const char *user)
{
    if (!fd_user_can_support_nopwd_login(user))
        return FALSE;
    gboolean member = FALSE;
    setgrent();
    struct group *group;
    while ((group = getgrent()) != NULL) {
        if (strcmp(group->gr_name, "nopasswdlogin") == 0) {
            for (char **entry = group->gr_mem; *entry != NULL; entry++) {
                if (strcmp(*entry, user) == 0) {
                    member = TRUE;
                    break;
                }
            }
            break;
        }
    }
    endgrent();
    return member;
}

static void begin_verification(Verifier *verifier)
{
    if (permits_passwordless_login(verifier->user)) {
        emit_signal(verifier, "VerificationComplete", NULL);
        return;
    }
    if (verifier->pam != NULL)
        return;
    int status = start_pam(verifier);
    if (status != PAM_SUCCESS) {
        emit_signal(verifier, "VerificationFailed",
                    g_variant_new("(s)", pam_strerror(verifier->pam, status)));
        return;
    }
    g_mutex_lock(&verifier->conversation_lock);
    verifier->state = AUTHENTICATING;
    verifier->canceled = FALSE;
    verifier->worker = g_thread_new("verify_thread", verify_password, verifier);
    g_mutex_unlock(&verifier->conversation_lock);
}

static gboolean cancel_verification(Verifier *verifier, gboolean force)
{
    if (verifier->locked && !force)
        return TRUE;
    if (force)
        stop_account_poll(verifier);
    if (verifier->worker != NULL) {
        g_mutex_lock(&verifier->conversation_lock);
        verifier->canceled = TRUE;
        clear_answer(&verifier->answer);
        g_cond_signal(&verifier->conversation_ready);
        g_mutex_unlock(&verifier->conversation_lock);
        return TRUE;
    }
    verifier->state = IDLE;
    return end_pam(verifier, PAM_SUCCESS);
}

static gboolean ready_for_request(Verifier *verifier)
{
    return verifier->worker == NULL && verifier->state == IDLE;
}

static void handle_method(GDBusConnection *bus, const char *sender, const char *path,
                          const char *interface, const char *method, GVariant *parameters,
                          GDBusMethodInvocation *invocation, gpointer data)
{
    Verifier *verifier = data;
    gboolean result = FALSE;
    if (g_str_equal(method, "RegistVerifyInfo")) {
        result = ready_for_request(verifier);
        const char *service;
        g_variant_get(parameters, "(&s)", &service);
        if (result && !g_str_equal(verifier->service, service)) {
            end_pam(verifier, PAM_SUCCESS);
            g_free(verifier->service);
            verifier->service = g_strdup(service);
        }
    } else if (g_str_equal(method, "BeginVerification")) {
        result = ready_for_request(verifier);
        if (result)
            begin_verification(verifier);
    } else if (g_str_equal(method, "AnswerQuery")) {
        g_mutex_lock(&verifier->conversation_lock);
        result = verifier->state == WAITING_FOR_ANSWER && !verifier->canceled;
        if (result) {
            clear_answer(&verifier->answer);
            g_variant_get(parameters, "(s)", &verifier->answer);
            g_cond_signal(&verifier->conversation_ready);
        }
        g_mutex_unlock(&verifier->conversation_lock);
    } else if (g_str_equal(method, "GetAccountLocked")) {
        check_account(verifier);
        start_account_poll(verifier);
        result = verifier->locked;
    } else if (g_str_equal(method, "Cancel")) {
        gboolean force;
        g_variant_get(parameters, "(b)", &force);
        result = cancel_verification(verifier, force);
    } else if (g_str_equal(method, "Quit")) {
        g_dbus_method_invocation_return_value(invocation, NULL);
        g_main_loop_quit(verifier->loop);
        return;
    }
    g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", result));
}

static void login_signal(GDBusProxy *proxy, const char *sender, const char *signal,
                         GVariant *parameters, gpointer data)
{
    Verifier *verifier = data;
    if (g_str_equal(signal, "PrepareForSleep")) {
        gboolean sleep;
        g_variant_get(parameters, "(b)", &sleep);
        emit_signal(verifier, signal, g_variant_new("(b)", sleep));
        if (sleep)
            g_main_loop_quit(verifier->loop);
    }
}

int main(void)
{
    setlocale(LC_ALL, "");
    g_autoptr(GError) error = NULL;
    g_autoptr(GMainLoop) loop = g_main_loop_new(NULL, FALSE);
    g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
    if (bus == NULL) {
        g_warning("Could not connect to the session bus: %s", error->message);
        return EXIT_FAILURE;
    }
    g_autoptr(GDBusNodeInfo) info = g_dbus_node_info_new_for_xml(interface_xml, &error);
    if (info == NULL) {
        g_warning("Could not load the verifier interface: %s", error->message);
        return EXIT_FAILURE;
    }
    Verifier verifier = { .loop = loop, .bus = bus, .user = g_get_user_name(),
                          .dispatch_thread = g_thread_self() };
    const GDBusInterfaceVTable vtable = { .method_call = handle_method };
    verifier.registration = g_dbus_connection_register_object(bus, VERIFIER_PATH, info->interfaces[0],
                                                                &vtable, &verifier, NULL, &error);
    if (!verifier.registration) {
        g_warning("Could not register the verifier interface: %s", error->message);
        return EXIT_FAILURE;
    }
    verifier.service = g_strdup("cdos-screensaver-mix");
    g_mutex_init(&verifier.conversation_lock);
    g_cond_init(&verifier.conversation_ready);
    GObject *session = fd_session_get_default();
    gulong session_handler = 0;
    if (session != NULL)
        session_handler = g_signal_connect_swapped(session, "session-over", G_CALLBACK(g_main_loop_quit), loop);
    g_autoptr(GDBusProxy) login = g_dbus_proxy_new_for_bus_sync(G_BUS_TYPE_SYSTEM,
        G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START, NULL, LOGIN_NAME, "/org/freedesktop/login1",
        LOGIN_NAME ".Manager", NULL, NULL);
    gulong sleep_handler = 0;
    if (login != NULL)
        sleep_handler = g_signal_connect(login, "g-signal", G_CALLBACK(login_signal), &verifier);
    guint owner = g_bus_own_name_on_connection(bus, VERIFIER_NAME,
        G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT | G_BUS_NAME_OWNER_FLAGS_REPLACE, NULL, NULL, NULL, NULL);

    g_main_loop_run(loop);
    if (session_handler)
        g_signal_handler_disconnect(session, session_handler);
    if (sleep_handler)
        g_signal_handler_disconnect(login, sleep_handler);
    g_dbus_connection_unregister_object(bus, verifier.registration);
    cancel_verification(&verifier, TRUE);
    if (verifier.worker != NULL) {
        g_thread_join(g_steal_pointer(&verifier.worker));
        g_source_remove(verifier.finished_source);
        end_pam(&verifier, verifier.result);
    }
    g_dbus_connection_flush_sync(bus, NULL, NULL);
    g_bus_unown_name(owner);
    g_cond_clear(&verifier.conversation_ready);
    g_mutex_clear(&verifier.conversation_lock);
    g_free(verifier.service);
    raise(SIGTERM);
    return EXIT_SUCCESS;
}
