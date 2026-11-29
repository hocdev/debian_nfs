#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
output=$(realpath -m "$1")
found_gtk_source=$(cd "$2" && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"

mkdir found
cp "$found_gtk_source"/{Makefile,found-gtk3.c,found-gtk3.h} found/
cp found/found-gtk3.h found/gtk.h
make -C found all

interfaces=()
for xml in "$source_dir"/org.gnome.SessionManager*.xml; do
    name=$(basename "$xml" .xml)
    suffix=${name#org.gnome.SessionManager}
    suffix=${suffix#.}
    gdbus-codegen --generate-c-code "$name" --c-namespace Gsm \
        --annotate "$name" org.gtk.GDBus.C.Name "Exported${suffix:-Manager}" "$xml"
    interfaces+=("$name.c")
done

deps=(gtk+-3.0 gio-unix-2.0 libcanberra json-glib-1.0 libsystemd sm ice x11 xext xrender xtst)
flags=$(pkg-config --cflags "${deps[@]}")
read -r -a cflags <<< "$flags"
flags=$(pkg-config --libs "${deps[@]}")
read -r -a libs <<< "$flags"

mkdir -p "$(dirname "$output")"
gcc -std=gnu11 -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
    -Wno-deprecated-declarations -DHAVE_CONFIG_H \
    -I. -I"$source_dir" -I"$source_dir/egg" "${cflags[@]}" \
    "$source_dir"/*.c "$source_dir/egg/eggdesktopfile.c" "${interfaces[@]}" \
    found/libfound-gtk3.so.0.0.0 "${libs[@]}" -o "$output"
