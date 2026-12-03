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
mkdir -p "$work/pkgconfig" "$work/include/found"
cp "$packages/libfound-gtk3/src/found-gtk3.h" "$work/include/found/gtk.h"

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

meson setup "$work/build" "$source_dir/nemo-4.8.6" --prefix=/usr --libdir=lib/x86_64-linux-gnu \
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
