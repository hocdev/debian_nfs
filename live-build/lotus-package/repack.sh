#!/usr/bin/env bash
set -euo pipefail

deb=$1
source_dir=$(cd "$(dirname "$0")" && pwd)
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
root="$stage/package"
dpkg-deb -R "$deb" "$root"

version=$(dpkg-deb -f "$deb" Version)+vos1
arch=$(dpkg-deb -f "$deb" Architecture)
sed -i "s/^Version:.*/Version: $version/" "$root/DEBIAN/control"

lotus_dir="$root/usr/lib/vos/lotus"
install -d "$lotus_dir"
mv "$root/usr/bin/fcitx5-lotus-settings" "$lotus_dir/fcitx5-lotus-settings"
install -m 0755 "$source_dir/fcitx5-lotus-settings" "$root/usr/bin/fcitx5-lotus-settings"
install -m 0644 "$source_dir/fcitx-config-language" "$lotus_dir/"
install -m 0755 "$source_dir/start-lotus-servers" "$lotus_dir/"

g++ -std=c++17 -O2 -fPIC -shared -Wl,-z,defs \
    $(pkg-config --cflags Fcitx5Core) "$source_dir/../fcitx-tray-language.cpp" \
    $(pkg-config --libs Fcitx5Core) -ldl \
    -o "$lotus_dir/libfcitx-tray-language.so"

icons="$lotus_dir/icons/Found/status/scalable"
install -d "$icons"
install -m 0644 "$source_dir/icons/"*.svg "$icons/"
ln -s fcitx-lotus-off-default.svg "$icons/input-keyboard.svg"

# Share defaults across accounts so they disappear when APT removes Lotus.
for file in config profile conf/lotus.conf; do
    install -Dm 0644 "$source_dir/defaults/$file" "$lotus_dir/defaults/$file"
    install -d "$(dirname "$root/etc/xdg/fcitx5/$file")"
    ln -s "/usr/lib/vos/lotus/defaults/$file" "$root/etc/xdg/fcitx5/$file"
done

units="$root/usr/lib/systemd/system"
install -Dm 0644 "$source_dir/vos-lotus-server.service" "$units/vos-lotus-server.service"
install -d "$units/multi-user.target.wants"
ln -s ../vos-lotus-server.service "$units/multi-user.target.wants/vos-lotus-server.service"

install -m 0755 "$source_dir/prerm" "$root/DEBIAN/prerm"
cat "$source_dir/postrm-cleanup" >> "$root/DEBIAN/postrm"
(
    cd "$root"
    find . -path ./DEBIAN -prune -o -type f -printf '%P\0' |
        LC_ALL=C sort -z | xargs -0 md5sum > DEBIAN/md5sums
)
output="$(dirname "$deb")/fcitx5-lotus_${version}_${arch}.deb"
dpkg-deb --root-owner-group -b "$root" "$stage/lotus.deb"
mv "$stage/lotus.deb" "$output"
rm "$deb"
