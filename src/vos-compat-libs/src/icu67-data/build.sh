#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
output=$1
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

# Use the copy of ICU 67 data already shipped in the source archive.
python3 - "$source_dir/../icu67/icu_67.1.orig.tar.gz" > "$work/icudt67l.inc" <<'PY'
import sys
import tarfile

escapes = tuple(f"\\{byte:03o}".encode("ascii") for byte in range(256))
with tarfile.open(sys.argv[1], "r:gz") as archive:
    with archive.extractfile("icu/source/data/in/icudt67l.dat") as source:
        for block in iter(lambda: source.read(256), b""):
            sys.stdout.buffer.write(b'"' + b"".join(escapes[byte] for byte in block) + b'"\n')
PY

gcc -std=gnu11 -O2 -fPIC -shared -I"$work" -Wl,-soname,libicudata.so.67 \
    "$source_dir/icudata.c" -o "$output"
