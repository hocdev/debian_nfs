#!/usr/bin/env bash
# GNOME Shell 3.36.4 St, with the Cdos extensions used by Found Desktop.
# Mutter 6 API declarations are from Ubuntu's libmutter-6-dev 3.36.9-0ubuntu0.20.04.2.
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
output=$1
mutter_libdir=$2
croco_sources=$3
headers="$sources/mutter-6"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

bash "$croco_sources/build.sh" "$work/libcroco-0.6.so.3"

packages=(gtk+-3.0 gio-2.0 libxml-2.0 graphene-1.0 glesv2 json-glib-1.0 gsettings-desktop-schemas)
read -r -a cflags <<< "$(pkg-config --cflags "${packages[@]}")"
read -r -a libs <<< "$(pkg-config --libs "${packages[@]}")"

mkdir -p "$(dirname "$output")"
gcc -std=gnu11 -O2 -fPIC -shared -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
    -Wno-deprecated-declarations -Wl,-soname,libst-1.0.so -Wl,-z,defs \
    -Wl,--allow-shlib-undefined -Wl,--version-script="$sources/st.exports" \
    -Wl,-rpath,/usr/lib/x86_64-linux-gnu/mutter-6 \
    -I"$sources" -I"$sources/st" -I"$headers" -I"$headers/clutter" -I"$headers/cogl" \
    -I"$croco_sources" -DG_LOG_DOMAIN='"St"' -DST_COMPILATION -DHAVE_CONFIG_H \
    -DCLUTTER_ENABLE_EXPERIMENTAL_API -DCOGL_ENABLE_EXPERIMENTAL_API -DPREFIX='"/usr"' \
    -DLIBDIR='"/usr/lib/x86_64-linux-gnu"' -DPACKAGE_DATA_DIR='"/usr/share/found-desktop"' \
    "${cflags[@]}" "$sources"/st/st-*.c "$sources/st-enum-types.c" \
    "$mutter_libdir/mutter-6/libmutter-clutter-6.so.0.0.0" \
    "$mutter_libdir/mutter-6/libmutter-cogl-6.so.0.0.0" \
    "$mutter_libdir/libmutter-6.so.0.0.0" \
    "$work/libcroco-0.6.so.3" "${libs[@]}" -lm -o "$output"
