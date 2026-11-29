#!/usr/bin/env bash
set -euo pipefail

sources="$(cd "$(dirname "$0")" && pwd)"
libdir=$1
archive="$sources/mutter-3.36.9.tar.xz"
archive_sha256=2c5ce6b143295d27026156ff936cd8cceb88bddbed8bbcb7b5d28649bfda906d
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

printf '%s  %s\n' "$archive_sha256" "$archive" | sha256sum --check --status
mkdir -p "$work/source"
tar -xf "$archive" -C "$work/source" --strip-components=1
git -C "$work/source" apply --whitespace=error \
    "$sources/mutter-cogl-6.patch" "$sources/mutter-clutter-6.patch"
cp "$sources/meson.build" "$work/source/meson.build"

cogl=cogl/cogl/libmutter-cogl-6.so.0.0.0
clutter=clutter/clutter/libmutter-clutter-6.so.0.0.0
meson setup "$work/build" "$work/source" --prefix=/usr --libdir=lib/x86_64-linux-gnu \
    --buildtype=plain '-Dc_args=-O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -Wno-incompatible-pointer-types -Wno-deprecated-declarations -Wno-array-parameter'
ninja -C "$work/build" -j 4 "$cogl" "$clutter"
for library in "$cogl" "$clutter"; do
    patchelf --set-rpath /usr/lib/x86_64-linux-gnu/mutter-6 "$work/build/$library"
    install -D -s -m 755 "$work/build/$library" "$libdir/${library##*/}"
done
bash "$sources/../cogl-addons/build.sh" "$libdir" "$work/source/cogl" "$work/build/cogl"
bash "$sources/core-recovery/build.sh" "$libdir/../libmutter-6.so.0.0.0"
