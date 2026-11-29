#!/usr/bin/env bash
# libwacom 1.8.
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
mkdir -p "$(dirname "$output")"
cd "$sources"
gcc -std=gnu11 -O2 -fPIC -shared -D_FORTIFY_SOURCE=2 -fstack-protector-strong -fvisibility=hidden \
    -Wno-deprecated-declarations \
    -I. -Iinclude -DG_LOG_DOMAIN='"libwacom"' -DDATADIR='"/usr/share"' \
    -Wl,-z,defs,-soname,libwacom.so.2,--version-script,libwacom.sym \
    $(pkg-config --cflags gudev-1.0 glib-2.0) libwacom*.c \
    $(pkg-config --libs gudev-1.0 glib-2.0) -o "$output"
