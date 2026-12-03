#!/usr/bin/env bash
set -euo pipefail

output=$(realpath -m "$1")
revision=4f1ebed66b59e8d6fcf6e0a840b59157423e7551
checksum=c09a49910dec7ec893683723bd9e4ec434ed0898353165ed7da75f728560ff79
version=7.0.3-1
arch=$(dpkg --print-architecture)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

archive="$work/lotus.tar.gz"
curl --fail --silent --show-error --location --retry 3 \
    "https://codeload.github.com/LotusInputMethod/fcitx5-lotus/tar.gz/$revision" -o "$archive"
printf '%s  %s\n' "$checksum" "$archive" | sha256sum --check --status

mkdir -p "$work/source"
tar -xf "$archive" --strip-components=1 -C "$work/source"
cd "$work/source"
cp -a packaging/debian .
dpkg-buildpackage -b -us -uc -Pnocheck -j6
install -D -m 0644 "$work/fcitx5-lotus_${version}_$arch.deb" \
    "$output/fcitx5-lotus_${version}_$arch.deb"
