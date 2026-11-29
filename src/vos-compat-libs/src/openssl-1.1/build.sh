#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
output_dir=$(realpath -m "$1")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

tar -xzf "$source_dir/openssl-1.1.1n.tar.gz" -C "$work" --strip-components=1
cd "$work"
patch --batch -p1 < "$source_dir/vos-crypto.patch"
patch --batch -p1 < "$source_dir/vos-gmtls.patch"

cat > Configurations/99-vos.conf <<'CONF'
my %targets = (
    "debian-amd64" => { inherit_from => [ "linux-x86_64" ] },
);
CONF
./Configure debian-amd64 shared no-idea no-mdc2 enable-ec_nistp_64_gcc_128 enable-unit-test \
    --prefix=/usr --openssldir=/usr/lib/ssl --libdir=lib/x86_64-linux-gnu \
    -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -Wno-discarded-qualifiers -Wl,-z,relro,-z,now,-Bno-symbolic
make generate_crypto_objects
make -j4 build_generated
make -j4 libcrypto.so.1.1
make -j4 libssl.so.1.1
install -D -s -m 755 -t "$output_dir" libcrypto.so.1.1 libssl.so.1.1

gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -fPIC -fstack-protector-strong -D_FORTIFY_SOURCE=2 -shared \
    -Wl,-z,defs,-z,relro,-z,now -I"$work/include" \
    "$source_dir/gmi/gmi.c" "$source_dir/gmi/gmi-hw.S" \
    "$output_dir/libcrypto.so.1.1" -o "$work/gmi.so"
install -D -s -m 755 "$work/gmi.so" "$output_dir/engines-1.1/gmi.so"
