#!/usr/bin/env bash
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
src_root=$(cd "$sources/../../.." && pwd)
output=$1
archive="$sources/found-desktop-4.0.1.tar.gz"
archive_sha256=933735c127f960ddd725fd12366d0a097bff0ef2368c88c02c4137d6bac86908
mutter_libdir=$2
mutter_headers="$sources/../st/mutter-6"
croco_sources="$src_root/vos-compat-libs/src/libcroco"
desktop_libdir="${3:-$src_root/libfound-desktop-4/usr/lib/x86_64-linux-gnu}"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

printf '%s  %s\n' "$archive_sha256" "$archive" | sha256sum --check --status
mkdir -p "$work/source" "$work/pc" "$work/lib"
tar -xzf "$archive" -C "$work/source" --strip-components=1
git -C "$work/source" apply --whitespace=error "$sources/found-desktop-4.0.5.patch"
git -C "$work/source" apply --whitespace=error "$sources/desktop-api-declarations.patch"
git -C "$work/source" apply --whitespace=error "$sources/desktop-theme-and-taskbar.patch"
git -C "$work/source" apply --whitespace=error "$sources/desktop-context-menus.patch"

ln -s "$mutter_libdir/libmutter-6.so.0.0.0" "$work/lib/"
ln -s "$mutter_libdir/mutter-6/libmutter-clutter-6.so.0.0.0" "$work/lib/"
ln -s "$mutter_libdir/mutter-6/libmutter-cogl-6.so.0.0.0" "$work/lib/"
ln -s "$mutter_libdir/mutter-6/libmutter-cogl-pango-6.so.0.0.0" "$work/lib/"
ln -s "$mutter_libdir/mutter-6/libmutter-cogl-path-6.so.0.0.0" "$work/lib/"
bash "$croco_sources/build.sh" "$work/lib/libcroco-0.6.so.3"

for library in libmutter-6 mutter-clutter-6 mutter-cogl-6 mutter-cogl-pango-6; do
    soname="$library"
    if [[ "$library" == mutter-* ]]; then
        soname="lib$library"
    fi
    cat > "$work/pc/$library.pc" <<EOF
libdir=$work/lib
typelibdir=$work/lib

Name: $library
Description: Found Desktop Mutter 6 dependency
Version: 3.36.9
Requires: graphene-1.0 gio-2.0 gdk-x11-3.0 json-glib-1.0 glesv2 cairo pango gsettings-desktop-schemas
Libs: -L"\${libdir}" -Wl,--allow-shlib-undefined -l:$soname.so.0.0.0
Cflags: -I"$mutter_headers" -I"$mutter_headers/clutter" -I"$mutter_headers/cogl"
EOF
done

cat > "$work/pc/libcroco-0.6.pc" <<EOF
Name: libcroco
Description: Repository CSS parser
Version: 0.6.13
Requires: libxml-2.0 glib-2.0
Libs: -L"$work/lib" -l:libcroco-0.6.so.3
Cflags: -I"$croco_sources"
EOF

cat > "$work/pc/libfound-desktop-4.pc" <<EOF
Name: libfound-desktop-4
Description: Found Desktop session library
Version: 4.0.10
Libs: -L"$desktop_libdir" -Wl,--allow-shlib-undefined -l:libfound-desktop-4.so.0.0.0
EOF

export PKG_CONFIG_PATH="$work/pc${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
meson setup "$work/build" "$work/source" --prefix=/usr --libdir=lib/x86_64-linux-gnu \
    --libexecdir=libexec --buildtype=plain -Dtests=false -Dgtk_doc=false -Dintrospection=false -Dalsa=false \
    '-Dc_args=-Wno-incompatible-pointer-types -Wno-deprecated-declarations -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-discarded-qualifiers -Wno-pointer-sign -Wno-unused-label -Wno-cpp'
ninja -C "$work/build" -j 4 src/libcdos-desktop.so

library="$work/build/src/libcdos-desktop.so"
patchelf --set-rpath '$ORIGIN:/usr/lib/x86_64-linux-gnu/mutter-6' "$library"
install -D -s -m 755 "$library" "$output"
