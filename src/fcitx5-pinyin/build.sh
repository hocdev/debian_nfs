#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
output=$(realpath -m "$1")
version=$(dpkg-parsechangelog --file "$source_dir/src/debian/changelog" --show-field Version)
arch=$(dpkg --print-architecture)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

cp -a "$source_dir/src" "$work/source"
cd "$work/source"
# Windows checkouts can present every source file as executable in WSL.
find . -type f -exec chmod 0644 {} +
while IFS=$'\t' read -r path target; do
    ln -s -- "$target" "$path"
done < "$source_dir/symlinks.list"
chmod +x Messages.sh debian/rules debian/helper/find-fcitx-icon.sh

DEB_BUILD_OPTIONS="${DEB_BUILD_OPTIONS:+$DEB_BUILD_OPTIONS }nocheck" dpkg-buildpackage -b -us -uc -j6
install -D -m 0644 "$work/fcitx5-chinese-addons-data_${version}_all.deb" \
    "$output/fcitx5-chinese-addons-data_${version}_all.deb"
for package in fcitx5-pinyin fcitx5-module-punctuation fcitx5-module-pinyinhelper \
               fcitx5-module-fullwidth fcitx5-module-chttrans; do
    install -m 0644 "$work/${package}_${version}_$arch.deb" "$output/"
done
