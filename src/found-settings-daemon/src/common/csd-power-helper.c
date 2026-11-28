/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <gio/gio.h>
#include <stdio.h>
#include <string.h>

#define LOGIND_SERVICE "org.freedesktop.login1"
#define LOGIND_PATH "/org/freedesktop/login1"
#define LOGIND_MANAGER "org.freedesktop.login1.Manager"

static gboolean
can_sleep (GDBusConnection *bus, const char *query, const char *state)
{
    char states[1025] = {0};
    gboolean acpi_support = TRUE;
    FILE *file = fopen ("/etc/acpi/supports", "r");
    if (file != NULL) {
        size_t length = fread (states, 1, sizeof states - 1, file);
        fclose (file);
        if (length >= strlen (state))
            acpi_support = strstr (states, state) != NULL;
    } else {
        g_warning ("ACPI supports file is not found.");
    }

    g_autoptr(GError) error = NULL;
    g_autoptr(GVariant) result = g_dbus_connection_call_sync (
        bus, LOGIND_SERVICE, LOGIND_PATH, LOGIND_MANAGER, query, NULL,
        G_VARIANT_TYPE ("(s)"), G_DBUS_CALL_FLAGS_NONE, G_MAXINT, NULL, &error);

    if (result == NULL) {
        g_warning ("Call login1 method(%s) failed: %s", query, error->message);
        return FALSE;
    }

    const char *answer;
    g_variant_get (result, "(&s)", &answer);
    gboolean supported = g_str_equal (answer, "yes");
    g_message ("Check acpi action: %s = %d, acpi_support = %d.",
               query, supported, acpi_support);
    return supported && acpi_support;
}

static void
run_power_action (const char *method, const char *query, const char *state)
{
    g_autoptr(GDBusConnection) bus = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, NULL);
    if (bus == NULL || (query != NULL && !can_sleep (bus, query, state)))
        return;

    g_dbus_connection_call (bus, LOGIND_SERVICE, LOGIND_PATH, LOGIND_MANAGER,
                            method, g_variant_new ("(b)", query != NULL), NULL,
                            G_DBUS_CALL_FLAGS_NONE, G_MAXINT, NULL, NULL, NULL);
}

void csd_power_suspend (void)
{
    run_power_action ("Suspend", "CanSuspend", "S3");
}

void csd_power_poweroff (void)
{
    run_power_action ("PowerOff", NULL, NULL);
}

void csd_power_hibernate (void)
{
    run_power_action ("Hibernate", "CanHibernate", "S4");
}
