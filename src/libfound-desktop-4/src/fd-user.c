#include <glib.h>
#include <act/act.h>
#include <grp.h>
#include <stdlib.h>
#include <string.h>

static gboolean
user_in_group(const gchar *username, const gchar *groupname)
{
    struct group *grp;
    if (!username || !groupname)
        return FALSE;
    grp = getgrnam(groupname);
    if (!grp || !grp->gr_mem)
        return FALSE;
    for (gchar **m = grp->gr_mem; *m != NULL; m++) {
        if (g_strcmp0(*m, username) == 0)
            return TRUE;
    }
    return FALSE;
}

static gboolean
set_user_group_membership(const gchar *groupname, const gchar *username, gboolean enable)
{
    if (!username || !groupname)
        return FALSE;
    gboolean current = user_in_group(username, groupname);
    if (current == enable)
        return TRUE;

    gchar *cmd = g_strdup_printf("pkexec /usr/bin/gpasswd %s %s %s",
                                 enable ? "-a" : "-d", username, groupname);
    int rc = system(cmd);
    g_free(cmd);
    return rc == 0;
}

gboolean
fd_user_can_support_automatic_login(const gchar *username)
{
    return user_in_group(username, "AutoLogin");
}

gboolean
fd_user_can_support_nopwd_login(const gchar *username)
{
    return user_in_group(username, "NopwdLogin");
}

gboolean
fd_user_set_support_automatic_login(const gchar *username, gboolean enable)
{
    return set_user_group_membership("AutoLogin", username, enable);
}

gboolean
fd_user_set_support_nopwd_login(const gchar *username, gboolean enable)
{
    return set_user_group_membership("NopwdLogin", username, enable);
}

gboolean
fd_user_get_automatic_login(const gchar *username)
{
    ActUserManager *mgr = act_user_manager_get_default();
    if (!mgr || !username)
        return FALSE;
    ActUser *user = act_user_manager_get_user(mgr, username);
    if (!user)
        return FALSE;
    return act_user_get_automatic_login(user);
}

void
fd_user_set_automatic_login(const gchar *username, gboolean enabled)
{
    ActUserManager *mgr = act_user_manager_get_default();
    if (!mgr || !username)
        return;
    ActUser *user = act_user_manager_get_user(mgr, username);
    if (!user)
        return;
    act_user_set_automatic_login(user, enabled);
}

gboolean
fd_user_get_nopwd_login(const gchar *username)
{
    ActUserManager *mgr = act_user_manager_get_default();
    if (!mgr || !username)
        return FALSE;
    ActUser *user = act_user_manager_get_user(mgr, username);
    if (!user)
        return FALSE;
    return act_user_get_password_mode(user) == ACT_USER_PASSWORD_MODE_NONE;
}

void
fd_user_set_nopwd_login(const gchar *username, gboolean enabled)
{
    ActUserManager *mgr = act_user_manager_get_default();
    if (!mgr || !username)
        return;
    ActUser *user = act_user_manager_get_user(mgr, username);
    if (!user)
        return;
    act_user_set_password_mode(user,
        enabled ? ACT_USER_PASSWORD_MODE_NONE : ACT_USER_PASSWORD_MODE_REGULAR);
}

const gchar *
fd_user_get_display_name_by_user(ActUser *user)
{
    if (!user)
        return NULL;
    const gchar *real_name = act_user_get_real_name(user);
    if (real_name && real_name[0] != '\0')
        return real_name;
    return act_user_get_user_name(user);
}

const gchar *
fd_user_get_display_name_by_username(const gchar *username)
{
    ActUserManager *mgr = act_user_manager_get_default();
    if (!mgr || !username)
        return username;
    ActUser *user = act_user_manager_get_user(mgr, username);
    if (!user)
        return username;
    return fd_user_get_display_name_by_user(user);
}
