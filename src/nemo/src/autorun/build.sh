#!/usr/bin/env bash
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
mkdir -p "$(dirname "$output")"
gcc -std=gnu11 -O2 -D_FORTIFY_SOURCE=2 -fstack-protector-strong -Wno-deprecated-declarations \
    -rdynamic -Wl,-rpath,'$ORIGIN/../libnemo-extension' -I"$sources" \
    $(pkg-config --cflags gtk+-3.0) "$sources/nemo-autorun-software.c" \
    "$sources/libnemo-private/nemo-icon-info.c" "$sources/libnemo-private/nemo-default-file-icon.c" \
    $(pkg-config --libs gtk+-3.0) -o "$output"
