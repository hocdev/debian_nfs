#!/usr/bin/env bash
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
packages=$(realpath "$sources/../..")
target=$1
compat_libdir=$2
found_gtk_libdir=$3
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

mkdir -p "$work/pc" "$work/include/found" "$work/include/cdos-settings-daemon"
cp "$packages/libfound-gtk3/src/found-gtk3.h" "$work/include/found/gtk.h"
cp "$packages/found-settings-daemon/src/power/csd-enums.h" "$work/include/cdos-settings-daemon/"

cat >"$work/pc/libfound-gtk3.pc" <<PC
Name: libfound-gtk3
Description: Found GTK extensions
Version: 4.0
Requires: gtk+-3.0
Cflags: -I$work/include
Libs: -L$found_gtk_libdir -l:libfound-gtk3.so.0
PC
cat >"$work/pc/found-settings-daemon.pc" <<PC
Name: found-settings-daemon
Description: Found Settings Daemon headers
Version: 4.0.5
Cflags: -I$work/include
PC
cat >"$work/pc/gnome-desktop-3.0.pc" <<PC
Name: gnome-desktop-3.0
Description: VOS GNOME Desktop ABI
Version: 3.38.5
Requires: gtk+-3.0
Cflags: -I$packages/vos-compat-libs/src/gnome-desktop
Libs: -L$compat_libdir -l:libgnome-desktop-3.so.19
PC

bash "$sources/build-print-libraries.sh" "$work/printing"
export PKG_CONFIG_PATH="$work/pc:$work/printing/prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
meson setup "$work/build" "$sources/foundui" --prefix=/usr --libexecdir=libexec \
    --wrap-mode=nodownload --buildtype=release -Dcheese=false -Dprivileged_group=sudo
desktop_targets=()
for panel in info-privacy info-protocol online-accounts; do
    desktop_targets+=("panels/$panel/found-$panel-panel.desktop")
done
ninja -C "$work/build" -j6 shell/found-control-center "${desktop_targets[@]}"
install -D -s -m 0755 "$work/build/shell/found-control-center" "$target"
for source_dir in libcupsfilters-2.0.0 libppd-2.1.1; do
    for notice in LICENSE NOTICE COPYING; do
        install -D -m 0644 "$work/printing/$source_dir/$notice" \
            "$(dirname "$target")/../share/doc/found-control-center/$source_dir/$notice"
    done
done
for desktop in "${desktop_targets[@]}"; do
    install -D -m 0644 "$work/build/$desktop" "$(dirname "$target")/../share/applications/${desktop##*/}"
done
