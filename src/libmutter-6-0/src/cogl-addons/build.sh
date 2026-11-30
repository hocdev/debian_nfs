#!/usr/bin/env bash
# Cogl Pango and Path from Mutter 3.36.9.
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
libdir="$1"
cogl_source="$2"
cogl_build="$3"
cogl="$libdir/libmutter-cogl-6.so.0.0.0"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/cogl-path"

path_sources="$sources/cogl-path"
tessellator="$path_sources/tesselator"
for suffix in c h; do
    glib-mkenums --template "$path_sources/cogl-path-enum-types.$suffix.in" \
        "$path_sources/cogl-path-types.h" >"$work/cogl-path/cogl-path-enum-types.$suffix"
done

flags=(-O2 -D_FORTIFY_SOURCE=2 -fstack-protector-strong -fPIC -shared -fvisibility=hidden
       -Wno-incompatible-pointer-types -Wno-array-parameter
       -DCOGL_COMPILATION -I"$cogl_build" -I"$cogl_build/cogl"
       -I"$cogl_source" -I"$cogl_source/cogl" -I"$sources" -I"$work"
       -Wl,-z,defs -Wl,-rpath,/usr/lib/x86_64-linux-gnu/mutter-6)
common=(cairo gdk-pixbuf-2.0 graphene-1.0 gio-2.0)
gcc "${flags[@]}" $(pkg-config --cflags "${common[@]}" pangocairo) \
    "$sources"/cogl-pango/*.c "$cogl" $(pkg-config --libs pangocairo) \
    -Wl,-soname,libmutter-cogl-pango-6.so.0 -o "$libdir/libmutter-cogl-pango-6.so.0.0.0"
gcc "${flags[@]}" -I"$work/cogl-path" -I"$path_sources" $(pkg-config --cflags "${common[@]}") \
    "$path_sources/cogl-path.c" "$tessellator/"{dict,geom,mesh,normal,priorityq,render,sweep,tess,tessmono}.c \
    "$work/cogl-path/cogl-path-enum-types.c" "$cogl" $(pkg-config --libs gobject-2.0) -lm \
    -Wl,-soname,libmutter-cogl-path-6.so.0 -o "$libdir/libmutter-cogl-path-6.so.0.0.0"
