#!/usr/bin/env bash
# GNOME Desktop 3.38.5 with the Debian 3.38.5-3 patches.
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT
target="libgnome-desktop/libgnome-desktop-3.so.19.0.10"
meson setup "$build_dir" "$sources" --prefix=/usr --buildtype=release \
    -Ddesktop_docs=false -Ddebug_tools=false -Dsystemd=enabled -Dudev=enabled \
    '-Dc_args=-Wno-deprecated-declarations'
ninja -C "$build_dir" "$target"
install -D -m 755 "$build_dir/$target" "$output"
