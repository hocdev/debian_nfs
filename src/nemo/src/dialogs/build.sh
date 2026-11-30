#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
packages=$(realpath "$source_dir/../../..")
bin_dir=$1
lib_dir=$2
shift 2
if (( $# == 0 )); then
    set -- nemo-open-with nemo-connect-server
fi
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
archive="$source_dir/nemo-4.8.6-foundui.tar.gz"
printf '%s  %s\n' 2dbef8f77bbcff597feeae441dedbafda8c6223915310c735dc6ec6ab25f257c "$archive" \
    | sha256sum --check --status
mkdir -p "$work/source" "$work/pkgconfig" "$work/include/found"
tar -xf "$archive" -C "$work/source" --strip-components=1
patch -d "$work/source" -p1 --fuzz=0 <"$source_dir/bookworm.patch"
for program in "$@"; do
    case "$program" in
      nemo|nemo-desktop)
        for source_patch in desktop-reload file-classification trash-actions volume-storage tracker-search video-thumbnail desktop-link-names rename-confirmation location-entry-smb duplicate-icon-placement rename-filename-rules search-toolbar-history desktop-link-exec extension-refresh noncomposited-desktop-background dot-hidden-properties; do
            patch -d "$work/source" -p1 --fuzz=0 <"$source_dir/$source_patch.patch"
        done
        break
        ;;
    esac
done
# This package already supplies the desktop files, translations and schemas.
sed -i -E "/^subdir\('(install-scripts|data|files|po|test|docs)'\)$/d" "$work/source/meson.build"
cp "$packages/libfound-gtk3/src/found-gtk3.h" "$work/include/found/gtk.h"
sed -i 's/GTK_WIDGET_ATTENTION_/GTK_ATTENTION_/g' \
    "$work/source/eel/eel-stock-dialogs.c" \
    "$work/source/libnemo-private/nemo-file-operations.c" \
    "$work/source/libnemo-private/nemo-file-conflict-dialog.c"

# Use the VOS libraries which ship alongside Nemo, with their repository headers.
write_pc() {
    local name=$1 version=$2 library=$3 includes=$4
    cat >"$work/pkgconfig/$name.pc" <<EOF
Name: $name
Description: VOS $name
Version: $version
Libs: -L$lib_dir -Wl,-rpath-link,$lib_dir -Wl,-rpath-link,$lib_dir/tracker-2.0 -l:$library
Cflags: -I$includes
EOF
}
compat="$packages/vos-compat-libs/src"
write_pc libfound-gtk3 4.0.0 libfound-gtk3.so.0 "$work/include"
write_pc xapp 2.0.7 libxapp.so.1 "$packages/libxapp1/src"
write_pc gnome-desktop-3.0 3.38.5 libgnome-desktop-3.so.19 "$compat/gnome-desktop"
write_pc tracker-sparql-2.0 2.3.6 libtracker-sparql-2.0.so.0 "$compat/tracker/src"
export PKG_CONFIG_PATH="$work/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

meson setup "$work/build" "$work/source" --prefix=/usr --libdir=lib/x86_64-linux-gnu \
    --buildtype=release -Dgtk_doc=false -Dtracker=true
targets=()
for program in "$@"; do
    targets+=("src/$program")
done
ninja -C "$work/build" -j 6 "${targets[@]}"
for program in "$@"; do
    patchelf --remove-rpath "$work/build/src/$program"
    install -D -s -m 755 "$work/build/src/$program" "$bin_dir/$program"
done
