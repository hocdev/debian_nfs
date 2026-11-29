#!/usr/bin/env bash
set -euo pipefail
source_dir="$(cd "$(dirname "$0")" && pwd)"
output="$1"
extension_source="$2"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

extension="$work/libnemo-extension.so.1.4.0"
bash "$extension_source/build.sh" "$extension"
mkdir -p "$(dirname "$output")"
gcc -std=gnu11 -O2 -D_FORTIFY_SOURCE=2 -fstack-protector-strong \
    -Wall -Wextra -Wno-unused-parameter -rdynamic -I"$source_dir" -I"$extension_source" \
    -DG_LOG_DOMAIN='"Nemo"' -DNEMO_EXTENSIONDIR='"/usr/lib/x86_64-linux-gnu/nemo/extensions-3.0"' \
    -Wl,-rpath,'$ORIGIN/../libnemo-extension' \
    $(pkg-config --cflags gmodule-2.0 gio-2.0) "$source_dir"/nemo-extensions-list.c \
    "$source_dir/nemo-module-type.c" "$extension" $(pkg-config --libs gmodule-2.0 gio-2.0) \
    -o "$output"
