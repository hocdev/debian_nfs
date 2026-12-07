#!/bin/bash
set -euo pipefail

work=$1
prefix="$work/prefix"
mkdir -p "$work"
cd "$work"

curl --fail --location --retry 3 -o libcupsfilters.tar.xz \
    https://deb.debian.org/debian/pool/main/libc/libcupsfilters/libcupsfilters_2.0.0.orig.tar.xz
curl --fail --location --retry 3 -o libppd.tar.gz \
    https://github.com/OpenPrinting/libppd/releases/download/2.1.1/libppd-2.1.1.tar.gz
curl --fail --location --retry 3 -o libcupsfilters-debian.tar.xz \
    https://deb.debian.org/debian/pool/main/libc/libcupsfilters/libcupsfilters_2.0.0-3+deb13u1.debian.tar.xz
sha256sum --check <<'SUMS'
542f2bfbc58136a4743c11dc8c86cee03c9aca705612654e36ac34aa0d9aa601  libcupsfilters.tar.xz
b356aeed1335ef0ca7f799741782a2544e7acee63fb4b047b94e4e0395a9cb62  libppd.tar.gz
d19c777c84b47580966c3f1009bd0afd4760a2a0c4ee889a75dfe8ff5ce90a5d  libcupsfilters-debian.tar.xz
SUMS
tar -xf libcupsfilters.tar.xz
tar -xf libppd.tar.gz

# Bookworm ships libcupsfilters 1.x. Link the newer printing libraries
# into Found Control Center so legacy PPD handling does not change other apps.
(
    cd libcupsfilters-2.0.0
    tar -xf ../libcupsfilters-debian.tar.xz
    while read -r security_patch; do
        [[ -n "$security_patch" ]] || continue
        patch --batch --fuzz=0 -p1 <"debian/patches/$security_patch"
    done <debian/patches/series
    ./configure --prefix="$prefix" --disable-mutool --disable-shared --enable-static \
        CFLAGS=-fPIC CXXFLAGS=-fPIC
    make -j4
    make install CUPS_DATADIR="$prefix/share/cups"
)
(
    cd libppd-2.1.1
    python3 - <<'PY'
from pathlib import Path

# Allow space for CUPS_SERVERBIN plus the filter name. Never stat a truncated
# path, since it could identify a different filter than the one in the PPD.
source = Path("ppd/ppd-test.c")
text = source.read_text()
first = text.index("    pathprog[1024];")
last = text.index("\n}\n", first)
body = text[first:last]
assert body.count("snprintf(pathprog,") == 13
assert body.count("stat(pathprog, &fileinfo))") == 7
body = body.replace("pathprog[1024];", "pathprog[4096];")
body = body.replace("  int cost;", "  int path_length;\n  int cost;")
body = body.replace("char str_format[2048];", "char str_format[8192];")
body = body.replace("snprintf(pathprog,", "path_length = snprintf(pathprog,")
body = body.replace("stat(pathprog, &fileinfo))",
                    "path_length < 0 || (size_t)path_length >= sizeof(pathprog) ||\n"
                    "        stat(pathprog, &fileinfo))")
source.write_text(text[:first] + body + text[last:])
PY
    export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    ./configure --prefix="$prefix" --disable-mutool --disable-shared --enable-static \
        CPPFLAGS="-I$prefix/include" CFLAGS=-fPIC CXXFLAGS=-fPIC
    make -j4
    make install
)
