#!/usr/bin/env bash
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
packages=$(realpath "$sources/../..")
target=$1
compat_libdir=$2
found_gtk_libdir=$3
revision=22a37415013839c4eaf32061dcb70069277821b9
archive_sha256=01b701bb316a626bc44ec096e9c75bdb1cdc31c18345bce733d3a83d3ad1dc09
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

git -C "$work" init -q
git -C "$work" fetch --quiet --depth=1 https://gitee.com/src-anolis-foundui/found-control-center.git "$revision"
git -C "$work" cat-file blob FETCH_HEAD:found-control-center-3.38.4.tar.gz >"$work/source.tar.gz"
printf '%s  %s\n' "$archive_sha256" "$work/source.tar.gz" | sha256sum --check --status

mkdir -p "$work/source" "$work/pc" "$work/include/found" "$work/include/cdos-settings-daemon"
tar -xf "$work/source.tar.gz" -C "$work/source" --strip-components=1
patch -d "$work/source" -p1 --fuzz=0 <"$sources/foundui-bookworm.patch"
cp -a "$sources/panels" "$work/source/panels/vos"
cp "$sources/online-accounts.ui" "$work/source/panels/online-accounts/online-accounts.ui"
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

export PKG_CONFIG_PATH="$work/pc${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
meson setup "$work/build" "$work/source" --prefix=/usr --libexecdir=libexec \
    --buildtype=release -Dcheese=false -Dprivileged_group=sudo
desktop_targets=()
for panel in info-privacy info-protocol online-accounts; do
    desktop_targets+=("panels/$panel/found-$panel-panel.desktop")
done
ninja -C "$work/build" -j6 shell/found-control-center "${desktop_targets[@]}"
install -D -s -m 0755 "$work/build/shell/found-control-center" "$target"
for desktop in "${desktop_targets[@]}"; do
    install -D -m 0644 "$work/build/$desktop" "$(dirname "$target")/../share/applications/${desktop##*/}"
done
