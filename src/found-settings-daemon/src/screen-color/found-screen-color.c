/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "colorramp.h"

#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <xcb/randr.h>
#include <xcb/xcb.h>

extern int fd_dmi_get_chassis_type (void);

#define SETTINGS_FILE "/etc/desktop/global-settings"
#define COLOR_SCHEMA "org.cdos.settings-daemon.plugins.color"

static gboolean
read_color_settings (color_setting_t *settings)
{
    if (!g_file_test (SETTINGS_FILE, G_FILE_TEST_EXISTS)) {
        g_warning ("Couldn't find global settings file.");
        return FALSE;
    }

    g_autoptr(GKeyFile) config = g_key_file_new ();
    g_autoptr(GError) error = NULL;
    if (!g_key_file_load_from_file (config, SETTINGS_FILE, G_KEY_FILE_KEEP_COMMENTS, &error)) {
        g_warning ("Couldn't load global settings cache: %s", error->message);
        return FALSE;
    }

    gboolean enabled = g_key_file_get_boolean (config, COLOR_SCHEMA, "night-light-enabled", NULL);
    int brightness = MAX (g_key_file_get_integer (config, COLOR_SCHEMA, "brightness-percentage", NULL), 0);
    int temperature = g_key_file_get_integer (config, COLOR_SCHEMA, "night-light-temperature", NULL);
    double start = g_key_file_get_double (config, COLOR_SCHEMA, "night-light-schedule-from", NULL);
    double end = g_key_file_get_double (config, COLOR_SCHEMA, "night-light-schedule-to", NULL);

    g_autoptr(GDateTime) time = g_date_time_new_now_local ();
    double hour = g_date_time_get_hour (time) + g_date_time_get_minute (time) / 60.0 +
                  g_date_time_get_second (time) / 3600.0;
    if (start >= end)
        end += 24.0;
    if (hour < start && hour < end)
        hour += 24.0;

    if (!enabled || hour < start || hour >= end || temperature == 0)
        temperature = 6500;
    if (temperature < 1000 || temperature > 25000) {
        fprintf (stderr, "The color temperature must be between %uK and %uK.\n", 1000u, 25000u);
        return FALSE;
    }

    settings->temperature = temperature;
    const int chassis = fd_dmi_get_chassis_type ();
    const double minimum_brightness = 0.2f;
    if (chassis == 1 || chassis == 2 || chassis == 3 || chassis == 8 || chassis == 11)
        settings->brightness = (1.0 - minimum_brightness) * brightness / 100.0 + minimum_brightness;

    fprintf (stderr, "enabled: %d, temperature: %d, brightness: %d.\n",
             enabled, temperature, brightness);
    return TRUE;
}

static gboolean
apply_ramp (xcb_connection_t *connection, xcb_randr_crtc_t crtc,
            const color_setting_t *settings)
{
    g_autofree xcb_randr_get_crtc_gamma_size_reply_t *size_reply =
        xcb_randr_get_crtc_gamma_size_reply (connection,
            xcb_randr_get_crtc_gamma_size (connection, crtc), NULL);
    if (size_reply == NULL) {
        fputs ("Unable to read RANDR Get CRTC Gamma Size\n", stderr);
        return FALSE;
    }

    uint16_t size = size_reply->size;
    if (size < 2) {
        fprintf (stderr, "Gamma ramp size too small: %u\n", size);
        return FALSE;
    }

    g_autofree xcb_randr_get_crtc_gamma_reply_t *gamma =
        xcb_randr_get_crtc_gamma_reply (connection,
            xcb_randr_get_crtc_gamma (connection, crtc), NULL);
    if (gamma == NULL) {
        fputs ("Unable to read RANDR Get CRTC Gamma\n", stderr);
        return FALSE;
    }

    g_autofree uint16_t *ramp = g_new (uint16_t, (size_t) size * 3);
    uint16_t *red = ramp;
    uint16_t *green = ramp + size;
    uint16_t *blue = ramp + size * 2;
    for (unsigned i = 0; i < size; i++) {
        uint16_t value = (uint16_t) ((double) i / size * (UINT16_MAX + 1));
        red[i] = green[i] = blue[i] = value;
    }
    colorramp_fill (red, green, blue, size, settings);

    xcb_void_cookie_t cookie = xcb_randr_set_crtc_gamma_checked (connection, crtc, size,
                                                               red, green, blue);
    g_autofree xcb_generic_error_t *error = xcb_request_check (connection, cookie);
    if (error != NULL) {
        fputs ("Unable to set RANDR Set CRTC Gamma\n", stderr);
        return FALSE;
    }
    return TRUE;
}

static gboolean
apply_screen_color (xcb_connection_t *connection, int screen_number,
                    const color_setting_t *settings)
{
    g_autofree xcb_randr_query_version_reply_t *version =
        xcb_randr_query_version_reply (connection, xcb_randr_query_version (connection, 1, 3), NULL);
    if (version == NULL) {
        fputs ("Unable to read RANDR Query Version\n", stderr);
        return FALSE;
    }
    if (version->major_version < 1 || (version->major_version == 1 && version->minor_version < 3)) {
        fprintf (stderr, "Unsupported RANDR version (%u.%u)\n",
                 version->major_version, version->minor_version);
        return FALSE;
    }

    xcb_screen_iterator_t screen = xcb_setup_roots_iterator (xcb_get_setup (connection));
    for (int i = 0; i < screen_number && screen.rem > 0; i++)
        xcb_screen_next (&screen);
    if (screen.rem == 0) {
        fprintf (stderr, "Screen %i could not be found.\n", screen_number);
        return FALSE;
    }

    g_autofree xcb_randr_get_screen_resources_current_reply_t *resources =
        xcb_randr_get_screen_resources_current_reply (
            connection, xcb_randr_get_screen_resources_current (connection, screen.data->root), NULL);
    if (resources == NULL) {
        fputs ("Unable to read RANDR Get Screen Resources Current\n", stderr);
        return FALSE;
    }

    xcb_randr_crtc_t *crtcs = xcb_randr_get_screen_resources_current_crtcs (resources);
    for (unsigned i = 0; i < resources->num_crtcs; i++) {
        if (!apply_ramp (connection, crtcs[i], settings)) {
            fputs ("Temperature adjustment failed.\n", stderr);
            return FALSE;
        }
    }
    return TRUE;
}

int
main (void)
{
    color_setting_t settings = { .gamma = { 1.0, 1.0, 1.0 }, .brightness = 1.0 };
    if (!read_color_settings (&settings))
        return 1;

    int screen;
    xcb_connection_t *connection = xcb_connect (NULL, &screen);
    gboolean applied = !xcb_connection_has_error (connection) &&
                       apply_screen_color (connection, screen, &settings);
    xcb_disconnect (connection);
    return applied ? 0 : 1;
}
