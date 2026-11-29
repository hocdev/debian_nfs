#!/usr/bin/env bash
set -euo pipefail
sources="$(cd "$(dirname "$0")" && pwd)"
output="$1"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
make -C "$sources" -j4 BUILD_DIR="$work"
install -D -m 755 "$work/libbfd-2.35.2-system.so" "$output"
