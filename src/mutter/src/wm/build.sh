#!/usr/bin/env bash
# Mutter 3.36.9 command and default compositor plugin.
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
stage="$1"
mutter_libdir="$2"
plugin_dir="$stage/usr/lib/x86_64-linux-gnu/mutter-6/plugins"
mutter_include="$sources/mutter-6"
deps=(glib-2.0 gio-2.0 gobject-2.0 gmodule-2.0 gtk+-3.0 json-glib-1.0
      gsettings-desktop-schemas graphene-1.0)

mkdir -p "$stage/usr/bin" "$plugin_dir"
flags=(-I"$sources" -I"$mutter_include" -I"$mutter_include/clutter" -I"$mutter_include/cogl"
       -O2 -D_FORTIFY_SOURCE=2 -fstack-protector-strong)
gcc "${flags[@]}" $(pkg-config --cflags "${deps[@]}") "$sources/core/mutter.c" \
    -Wl,--allow-shlib-undefined -Wl,-rpath,/usr/lib/x86_64-linux-gnu/mutter-6 \
    "$mutter_libdir/libmutter-6.so.0.0.0" $(pkg-config --libs "${deps[@]}") -o "$stage/usr/bin/mutter"
gcc "${flags[@]}" -shared -fPIC -Wno-deprecated-declarations \
    -DCOGL_ENABLE_EXPERIMENTAL_API -DCLUTTER_ENABLE_EXPERIMENTAL_API \
    $(pkg-config --cflags "${deps[@]}") "$sources/compositor/plugins/default.c" \
    "$mutter_libdir/mutter-6/libmutter-clutter-6.so.0.0.0" \
    -Wl,-soname,libdefault.so $(pkg-config --libs "${deps[@]}") -o "$plugin_dir/libdefault.so"
