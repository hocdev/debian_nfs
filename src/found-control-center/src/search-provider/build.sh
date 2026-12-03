#!/usr/bin/env bash
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
target=$1
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

printf '#define GETTEXT_PACKAGE "found-control-center-2.0"\n' >"$work/config.h"
gdbus-codegen --generate-c-code "$work/cc-shell-search-provider-generated" \
  --interface-prefix org.gnome. --c-namespace Cc "$sources/org.gnome.ShellSearchProvider2.xml"

gcc -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
  -fstack-protector-strong -D_FORTIFY_SOURCE=2 -DGNOMELOCALEDIR='"/usr/share/locale"' \
  -ffile-prefix-map="$sources"=. -ffile-prefix-map="$work"=. \
  -I"$sources" -I"$work" $(pkg-config --cflags gtk+-3.0 gio-unix-2.0 libselinux) \
  "$sources/cc-search-provider.c" "$sources/control-center-search-provider.c" \
  "$sources/cc-util.c" "$sources/shell/cc-panel-loader.c" "$sources/shell/cc-shell-model.c" \
  "$work/cc-shell-search-provider-generated.c" \
  $(pkg-config --libs gtk+-3.0 gio-unix-2.0 libselinux) -o "$work/provider"
install -D -s -m 755 "$work/provider" "$target"
