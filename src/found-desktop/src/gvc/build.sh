#!/usr/bin/env bash
# libgnome-volume-control, GNOME Shell 3.36.9 subproject revision
# 7a621180b46421e356b33972e3446775a504139c.
set -euo pipefail

sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
generated=$(mktemp -d)
trap 'rm -f -- "$generated/config.h" "$generated/gvc-enum-types.h" "$generated/gvc-enum-types.c"; rmdir -- "$generated"' EXIT

cd "$sources"
headers=(gvc-channel-map.h gvc-mixer-card.h gvc-mixer-control.h gvc-mixer-event-role.h
         gvc-mixer-sink.h gvc-mixer-sink-input.h gvc-mixer-source.h gvc-mixer-source-output.h
         gvc-mixer-stream.h gvc-mixer-ui-device.h)

printf '#define GETTEXT_PACKAGE "found-desktop"\n#define PACKAGE_VERSION "4.0.5"\n' > "$generated/config.h"
glib-mkenums --fhead '#pragma once\n#include <glib-object.h>\nG_BEGIN_DECLS\n' \
  --vhead 'GType @enum_name@_get_type (void) G_GNUC_CONST;\n#define @ENUMPREFIX@_TYPE_@ENUMSHORT@ (@enum_name@_get_type ())\n' \
  --ftail 'G_END_DECLS' "${headers[@]}" > "$generated/gvc-enum-types.h"
glib-mkenums --fhead '#include "gvc-enum-types.h"' --fprod '#include "@filename@"' \
  --vhead 'GType\n@enum_name@_get_type (void)\n{\n  static gsize type_id;\n  if (g_once_init_enter (&type_id)) {\n    static const G@Type@Value values[] = {' \
  --vprod '      { @VALUENAME@, "@VALUENAME@", "@valuenick@" },' \
  --vtail '      { 0, NULL, NULL }\n    };\n    GType type = g_@type@_register_static ("@EnumName@", values);\n    g_once_init_leave (&type_id, type);\n  }\n  return type_id;\n}\n' \
  "${headers[@]}" > "$generated/gvc-enum-types.c"

mkdir -p "$(dirname "$output")"
gcc -shared -fPIC -std=gnu11 -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
  -I. -I"$generated" -DG_LOG_DOMAIN='"Gvc"' -Wl,-z,defs,-soname,libgvc.so \
  $(pkg-config --cflags gio-2.0 libpulse libpulse-mainloop-glib) \
  gvc-*.c "$generated/gvc-enum-types.c" \
  $(pkg-config --libs gio-2.0 libpulse libpulse-mainloop-glib) -o "$output"
