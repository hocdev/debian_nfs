/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <string.h>
#include <unistd.h>

#define LED_DIRECTORY "/sys/class/leds"

static char *
find_keyboard_backlight (void)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GDir) directory = g_dir_open (LED_DIRECTORY, 0, &error);

    if (directory == NULL) {
        if (!g_error_matches (error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
            g_warning ("failed to open directory: %s", error->message);
        return NULL;
    }

    const char *name;
    while ((name = g_dir_read_name (directory)) != NULL) {
        if (strstr (name, "kbd_backlight") != NULL)
            return g_build_filename (LED_DIRECTORY, name, NULL);
    }
    return NULL;
}

int
main (int argc, char **argv)
{
    if (argc != 2) {
        g_warning ("Please input right parameters");
        return -1;
    }

    g_autofree char *directory = find_keyboard_backlight ();
    if (directory == NULL) {
        g_warning ("faild to find kbd_backlight file");
        return -1;
    }

    g_autofree char *maximum_path = g_build_filename (directory, "max_brightness", NULL);
    g_autofree char *maximum_text = NULL;
    g_autoptr(GError) error = NULL;
    if (!g_file_get_contents (maximum_path, &maximum_text, NULL, &error)) {
        g_warning ("failed to get max brightness: %s", error->message);
        return -1;
    }

    char *end;
    errno = 0;
    guint64 maximum = g_ascii_strtoull (maximum_text, &end, 10);
    if (errno != 0 || end == maximum_text || maximum > G_MAXINT) {
        g_warning ("failed to convert max brightness: %s", maximum_text);
        return -1;
    }

    g_autofree char *path = g_build_filename (directory, "brightness", NULL);
    int fd = open (path, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        g_warning ("cannot find a keyboard backlight");
        return -1;
    }

    char buffer[16] = {0};
    ssize_t n_read = read (fd, buffer, sizeof buffer - 1);
    int status = -1;
    g_autofree char *value = NULL;

    if (n_read < 0) {
        g_warning ("cannot find a keyboard backlight");
        goto out;
    }

    errno = 0;
    gint64 current = n_read > 0 ? g_ascii_strtoll (buffer, &end, 10) : 0;
    if (n_read > 0 && (errno != 0 || end == buffer || current < 0 || current > (gint64) maximum)) {
        g_warning ("failed to convert brightness: %s", buffer);
        goto out;
    }

    g_debug ("keyboard backlight brightness is %d  max_brightness is %d",
             (int) current, (int) maximum);
    int requested;
    if (g_str_equal (argv[1], "on")) {
        if (current != 0)
            goto out;
        requested = (int) maximum;
    } else if (g_str_equal (argv[1], "off")) {
        if (current <= 0)
            goto out;
        requested = 0;
    } else {
        g_warning ("get error parameter: %s", argv[1]);
        goto out;
    }

    value = g_strdup_printf ("%d", requested);
    size_t length = strlen (value);
    if (lseek (fd, 0, SEEK_SET) >= 0 && write (fd, value, length) == (ssize_t) length)
        status = 0;
    else
        g_warning ("failed to write brightness %s to kbd backlight device", value);

out:
    close (fd);
    return status;
}
