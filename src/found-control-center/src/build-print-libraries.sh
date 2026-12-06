#!/bin/bash
set -euo pipefail

work=$1
prefix="$work/prefix"
mkdir -p "$work"
cd "$work"

curl --fail --location --retry 3 -o libcupsfilters.tar.xz \
    https://deb.debian.org/debian/pool/main/libc/libcupsfilters/libcupsfilters_2.0.0.orig.tar.xz
curl --fail --location --retry 3 -o libppd.tar.gz \
    https://codeload.github.com/OpenPrinting/libppd/tar.gz/refs/tags/2.0.0
sha256sum --check <<'SUMS'
542f2bfbc58136a4743c11dc8c86cee03c9aca705612654e36ac34aa0d9aa601  libcupsfilters.tar.xz
2a9f37e2979d7ab3f1da51edb8bbc619ed21e65523ddbec257a95e1807b0554a  libppd.tar.gz
SUMS
tar -xf libcupsfilters.tar.xz
tar -xf libppd.tar.gz

# Bookworm ships libcupsfilters 1.x. Link the newer printing libraries
# into Found Control Center so legacy PPD handling does not change other apps.
(
    cd libcupsfilters-2.0.0
    ./configure --prefix="$prefix" --disable-mutool --disable-shared --enable-static \
        CFLAGS=-fPIC CXXFLAGS=-fPIC
    make -j4
    make install
)
(
    cd libppd-2.0.0
    export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    autoreconf --force --install
    ./configure --prefix="$prefix" --disable-mutool --disable-shared --enable-static \
        CPPFLAGS="-I$prefix/include" CFLAGS=-fPIC CXXFLAGS=-fPIC
    make -j4
    make install
)
