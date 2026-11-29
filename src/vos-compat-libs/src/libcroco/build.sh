#!/usr/bin/env bash
# GNU libcroco 0.6.13.
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
cd "$sources"
mkdir -p "$(dirname "$output")"
gcc -std=gnu11 -O2 -fPIC -shared -DHAVE_CONFIG_H -I. -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
    -Wl,-z,defs,-soname,libcroco-0.6.so.3 \
    $(pkg-config --cflags glib-2.0 libxml-2.0) cr-*.c \
    $(pkg-config --libs glib-2.0 libxml-2.0) -o "$output"
