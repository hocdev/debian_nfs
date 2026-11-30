#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
output_dir=$1
dependencies=(gtk+-3.0 gtk+-unix-print-3.0 poppler-glib pangocairo)
read -r -a dependency_cflags <<<"$(pkg-config --cflags "${dependencies[@]}")"
read -r -a dependency_libs <<<"$(pkg-config --libs "${dependencies[@]}")"
mkdir -p "$output_dir"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror \
    "${dependency_cflags[@]}" "$source_dir/nemo-print.c" "$source_dir/print-preview.c" \
    "$source_dir/print-text-settings.c" \
    -o "$output_dir/nemo-print" "${dependency_libs[@]}"
