#!/usr/bin/env bash
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
output=$1
archive="$sources/mutter-3.36.9-foundui.tar.gz"
archive_sha256=2bfd233dea11662d133f56c9127f4ad6c2c495d3af0938a7a3d756d84eb26231
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

printf '%s  %s\n' "$archive_sha256" "$archive" | sha256sum --check --status
mkdir -p "$work/source" "$work/graphics"
tar -xzf "$archive" -C "$work/source" --strip-components=1
git -C "$work/source" apply --whitespace=error "$sources/mutter-core-6.patch"
git -C "$work/source" apply --whitespace=error "$sources/mutter-watermark.patch"
git -C "$work/source" apply --whitespace=error "$sources/mutter-primary-monitor.patch"
git -C "$work/source" apply --whitespace=error "$sources/mutter-monitor-config-compat.patch"
git -C "$work/source" apply --whitespace=error "$sources/core-recovery-fix-warnings.patch"

# Compile against the same Cogl and Clutter internals used by the package.
tar -xf "$sources/../mutter-3.36.9.tar.xz" -C "$work/graphics" --strip-components=1
git -C "$work/graphics" apply --whitespace=error \
    "$sources/../mutter-cogl-6.patch" "$sources/../mutter-clutter-6.patch" "$sources/../mutter-fix-warnings.patch"
cp -a "$work/graphics/cogl/." "$work/source/cogl/"
cp -a "$work/graphics/clutter/." "$work/source/clutter/"

target=src/libmutter-6.so.0.0.0
meson setup "$work/build" "$work/source" --prefix=/usr --libdir=lib/x86_64-linux-gnu \
    --buildtype=plain -Dc_args=-O2 -Dtests=false -Dinstalled_tests=false \
    -Dintrospection=false -Dprofiler=false
ninja -C "$work/build" -j 6 "$target"

patchelf --set-rpath /usr/lib/x86_64-linux-gnu/mutter-6 "$work/build/$target"
install -D -s -m 755 "$work/build/$target" "$output"
