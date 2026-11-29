#!/usr/bin/env bash
# XApp 2.0.7 from Linux Mint. The package already carries the runtime data.
set -euo pipefail

source_dir="$(cd "$(dirname "$0")" && pwd)"
stage="$1"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

meson setup "$work" "$source_dir" --prefix=/usr --libdir=lib/x86_64-linux-gnu \
    --libexecdir=lib/x86_64-linux-gnu --buildtype=release -Dc_link_args=-rdynamic
ninja -C "$work" libxapp/libxapp.so.2.0.7 libxapp/libxapp-gtk3-module.so xapp-sn-watcher/xapp-sn-watcher
libdir="$stage/usr/lib/x86_64-linux-gnu"
install -Dm755 "$work/libxapp/libxapp.so.2.0.7" "$libdir/libxapp.so.2.0.7"
install -Dm755 "$work/libxapp/libxapp-gtk3-module.so" "$libdir/gtk-3.0/modules/libxapp-gtk3-module.so"
install -Dm755 "$work/xapp-sn-watcher/xapp-sn-watcher" "$libdir/xapps/sn-watcher/xapp-sn-watcher"
patchelf --set-rpath '$ORIGIN/../..' "$libdir/xapps/sn-watcher/xapp-sn-watcher"
