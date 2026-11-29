#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
output=$1
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

# Encode the upstream data package without adding a trailing C string byte.
python3 - "$source_dir/icudt67l.dat.xz" > "$work/icudt67l.inc" <<'PY'
import lzma
import sys

escapes = tuple(f"\\{byte:03o}".encode("ascii") for byte in range(256))
with lzma.open(sys.argv[1], "rb") as source:
    for block in iter(lambda: source.read(256), b""):
        sys.stdout.buffer.write(b'"' + b"".join(escapes[byte] for byte in block) + b'"\n')
PY

gcc -std=gnu11 -O2 -fPIC -shared -I"$work" -Wl,-soname,libicudata.so.67 \
    "$source_dir/icudata.c" -o "$output"
