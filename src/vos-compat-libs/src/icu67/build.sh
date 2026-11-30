#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
libdir=$(realpath -m "$1")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

# ICU 67.1 and the locale fixes from the Debian 67.1-7 source package.
archive="$source_dir/icu_67.1.orig.tar.gz"
debian="$source_dir/icu_67.1-7.debian.tar.xz"
printf '%s  %s\n' \
    4cf703370bee1a6d148496f3cb95bba60309f4df4087732d9a2b77c846827f52 "$archive" \
    9836cbc00bf8da459734c82ccd435d09674e85e268f272decf16dbfa0bda730e "$debian" \
    | sha256sum --check --status

mkdir -p "$work/source" "$work/build/bin" "$work/build/lib"
tar -xf "$archive" -C "$work/source" --strip-components=1
tar -xf "$debian" -C "$work" \
    debian/patches/ICU-13786_Fix_addLikelySubtags_minimizeSubtags.patch \
    debian/patches/locid_operators.patch

cd "$work/source"
patch -p1 --fuzz=0 <"$work/debian/patches/ICU-13786_Fix_addLikelySubtags_minimizeSubtags.patch"
patch -p1 --fuzz=0 <"$work/debian/patches/locid_operators.patch"
patch -p1 --fuzz=1 <patches/locid_operators.patch
# Keep the inline C++ constructors and destructors exported by Debian's GCC build.
patch -p1 --fuzz=0 <"$source_dir/icu67-weak-abi.patch"

cd "$work/build"
flags='-O2 -g0 -fstack-protector-strong -D_FORTIFY_SOURCE=2'
CFLAGS="$flags" CXXFLAGS="$flags -Wno-stringop-overflow -Wno-return-local-addr" \
    CPPFLAGS='-DU_TIMEZONE_FILES_DIR=/usr/share/zoneinfo-icu/44/le/' \
    "$work/source/source/configure" --prefix=/usr --libdir=/usr/lib/x86_64-linux-gnu \
    --disable-static --disable-tests --disable-samples

# Link against the data stub. The package uses the full libicudata built separately.
make -j6 -C stubdata
make -j6 -C common
make -j6 -C i18n
for library in libicuuc.so.67.1 libicui18n.so.67.1; do
    install -D -s -m 755 "lib/$library" "$libdir/$library"
done
