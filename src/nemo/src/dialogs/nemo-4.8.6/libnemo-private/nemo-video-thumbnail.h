/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <gdk-pixbuf/gdk-pixbuf.h>

void generate_video_thumbnail (const char *path, const char *output, int size);
GdkPixbuf *generate_video_thumbnail_pixbuf (const char *uri, int size);
