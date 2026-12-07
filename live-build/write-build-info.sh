#!/bin/bash
set -euo pipefail

script_dir=$(cd "$(dirname "$0")" && pwd)
source "$script_dir/../src/branding.env"
output=$1
timestamp=${SOURCE_DATE_EPOCH:-$(date +%s)}
build_date=$(date -u -d "@$timestamp" +%F)
mkdir -p "$(dirname "$output")"
cat >"$output" <<EOF
[System]
Product=VOS Desktop OS V${DESKTOP_VERSION}
Release=${DESKTOP_VERSION}-Desktop
Record=VOS-${build_date//-/}
EOF
