#include "installer.h"

#include <gio/gio.h>
#include <string.h>

gboolean vos_installer_verify_image(const char *image_path, const char *manifest_path, GError **error) {
    g_autofree char *manifest = NULL;
    if (!g_file_get_contents(manifest_path, &manifest, NULL, error))
        return FALSE;

    const gsize digest_len = g_checksum_type_get_length(G_CHECKSUM_SHA256) * 2;
    g_autofree char *expected = NULL;
    g_auto(GStrv) lines = g_strsplit(manifest, "\n", -1);
    for (char **entry = lines; *entry; entry++) {
        char *line = g_strchomp(*entry);
        if (strlen(line) < digest_len + 2 || line[digest_len] != ' ' ||
            (line[digest_len + 1] != ' ' && line[digest_len + 1] != '*'))
            continue;

        const char *path = line + digest_len + 2;
        if (g_str_has_prefix(path, "./"))
            path += 2;
        if (strcmp(path, SQUASHFS_RELATIVE_PATH) != 0)
            continue;

        for (gsize i = 0; i < digest_len; i++) {
            if (!g_ascii_isxdigit(line[i])) {
                g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                                    "The installation image has an invalid SHA-256 entry.");
                return FALSE;
            }
        }
        if (expected) {
            g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                                "The checksum list contains multiple entries for the installation image.");
            return FALSE;
        }
        expected = g_strndup(line, digest_len);
    }

    if (!expected) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            "The checksum list has no entry for the installation image.");
        return FALSE;
    }

    g_autoptr(GFile) file = g_file_new_for_path(image_path);
    g_autoptr(GFileInputStream) stream = g_file_read(file, NULL, error);
    if (!stream)
        return FALSE;

    g_autoptr(GChecksum) digest = g_checksum_new(G_CHECKSUM_SHA256);
    guchar buffer[128 * 1024];
    gssize bytes;
    while ((bytes = g_input_stream_read(G_INPUT_STREAM(stream), buffer, sizeof(buffer), NULL, error)) > 0)
        g_checksum_update(digest, buffer, bytes);
    if (bytes < 0)
        return FALSE;

    if (g_ascii_strcasecmp(expected, g_checksum_get_string(digest)) != 0) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            "The installation image does not match its SHA-256 checksum.");
        return FALSE;
    }
    return TRUE;
}
