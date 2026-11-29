#!/usr/bin/env bash
# Nemo 4.8.6 libnemo-extension.
set -euo pipefail

sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
generated=$(mktemp -d)
trap 'rm -f -- "$generated/nemo-resources.c"; rmdir -- "$generated"' EXIT
cd "$sources"
glib-compile-resources --generate-source --internal --c-name nemo --sourcedir=gresources \
    --target="$generated/nemo-resources.c" gresources/nemo.gresource.xml
mkdir -p "$(dirname "$output")"
gcc -O2 -fPIC -shared -fstack-protector-strong -D_FORTIFY_SOURCE=2 -I. \
    -Wl,-z,defs,-soname,libnemo-extension.so.1 \
    $(pkg-config --cflags gtk+-3.0 gio-2.0) libnemo-extension/*.c "$generated/nemo-resources.c" \
    $(pkg-config --libs gtk+-3.0 gio-2.0) -o "$output"
