#!/usr/bin/env bash
# Build the Debian Tracker 2.3.6 libraries from C with the ICU 67 ABI.
set -euo pipefail
source_dir="$(cd "$(dirname "$0")" && pwd)"
libdir="$1"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
make -C "$source_dir" -j4 BUILD_DIR="$work" COMPAT_LIBDIR="$libdir"
install -D -m 755 "$work/libtracker-data.so" "$libdir/tracker-2.0/libtracker-data.so"
install -D -m 755 "$work/libtracker-sparql-2.0.so.0.306.0" "$libdir/libtracker-sparql-2.0.so.0.306.0"
