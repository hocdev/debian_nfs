#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "$0")" && pwd)
output=$1
crypto=$2

gcc -O2 -fPIC -shared -DPADLOCK_ASM -fstack-protector-strong -D_FORTIFY_SOURCE=2 -Wl,-z,defs \
    -I"$source_dir/include" -I"$source_dir/../openssl-afalg/include" \
    "$source_dir/e_padlock.c" "$source_dir/padlock-x86_64.S" "$crypto" -o "$output"
