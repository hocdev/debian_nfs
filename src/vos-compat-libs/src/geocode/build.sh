#!/usr/bin/env bash
# Geocode-GLib 3.26.2.
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
generated=$(mktemp -d)
trap 'rm -f -- "$generated/geocode-glib/geocode-enum-types.h" "$generated/geocode-glib/geocode-enum-types.c"; rmdir -- "$generated/geocode-glib" "$generated"' EXIT
mkdir -p "$generated/geocode-glib" "$(dirname "$output")"
cd "$sources/geocode-glib"
headers=(geocode-glib.h geocode-location.h geocode-forward.h geocode-reverse.h
         geocode-error.h geocode-place.h geocode-bounding-box.h geocode-backend.h
         geocode-mock-backend.h geocode-nominatim.h)
for suffix in c h; do
    glib-mkenums --template "geocode-enum-types.$suffix.in" "${headers[@]}" \
      >"$generated/geocode-glib/geocode-enum-types.$suffix"
done
gcc -std=gnu11 -O2 -fPIC -shared -D_FORTIFY_SOURCE=2 -fstack-protector-strong \
    -Wno-deprecated-declarations \
    -I"$sources" -I"$generated" -I. -I"$generated/geocode-glib" \
    -Wl,-z,defs,-soname,libgeocode-glib.so.0,--version-script,geocode-glib.map \
    $(pkg-config --cflags gio-2.0 json-glib-1.0 libsoup-2.4) geocode-*.c \
    "$generated/geocode-glib/geocode-enum-types.c" \
    $(pkg-config --libs gio-2.0 json-glib-1.0 libsoup-2.4) -lm -o "$output"
