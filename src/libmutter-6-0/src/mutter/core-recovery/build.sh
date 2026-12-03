#!/usr/bin/env bash
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
output=$1
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

mkdir -p "$work/source" "$work/graphics"
cp -a "$sources/mutter-3.36.9/." "$work/source/"

# Compile against the same Cogl and Clutter internals used by the package.
tar -xf "$sources/../mutter-3.36.9.tar.xz" -C "$work/graphics" --strip-components=1
git -C "$work/graphics" apply --whitespace=error \
    "$sources/../mutter-cogl-6.patch" "$sources/../mutter-clutter-6.patch"
cp -a "$work/graphics/cogl" "$work/source/cogl"
cp -a "$work/graphics/clutter" "$work/source/clutter"

target=src/libmutter-6.so.0.0.0
meson setup "$work/build" "$work/source" --prefix=/usr --libdir=lib/x86_64-linux-gnu \
    --buildtype=plain -Dc_args=-O2 -Dtests=false -Dinstalled_tests=false \
    -Dintrospection=false -Dprofiler=false
ninja -C "$work/build" -j 6 "$target"

patchelf --set-rpath /usr/lib/x86_64-linux-gnu/mutter-6 "$work/build/$target"
install -D -s -m 755 "$work/build/$target" "$output"
