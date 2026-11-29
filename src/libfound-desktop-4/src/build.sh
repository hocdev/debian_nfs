#!/usr/bin/env bash
set -euo pipefail

SRC_DIR="$(cd "$(dirname "$0")" && pwd)"
OUT_LIB="$1"

WORK=$(mktemp -d)
trap 'rm -rf -- "$WORK"' EXIT

# Generate D-Bus code from XML
gdbus-codegen \
  --interface-prefix org.gnome.Mutter \
  --c-namespace MetaDBus \
  --generate-c-code "$WORK/meta-dbus-xrandr" \
  "$SRC_DIR/gd/xrandr.xml"

gdbus-codegen \
  --interface-prefix org.gnome.Mutter \
  --c-namespace MetaDBus \
  --c-generate-object-manager \
  --generate-c-code "$WORK/meta-dbus-idle-monitor" \
  "$SRC_DIR/gd/idle-monitor.xml"

# Generate config.h for gnome-desktop derived sources
cat > "$WORK/config.h" <<'EOF'
#pragma once
#define GETTEXT_PACKAGE "libfound-desktop"
#define PACKAGE_VERSION "4.0.10"
#define GNOMELOCALEDIR "/usr/share/locale"
#define LIBLOCALEDIR "/usr/lib/locale"
#define ISO_CODES_PREFIX "/usr"
#define FONTCONFIG_CACHE_PATH "/var/cache/fontconfig"
#define XKB_BASE "/usr/share/X11/xkb"
#define HAVE_SYSTEMD 1
#define HAVE_UDEV 1
#define HAVE_SECCOMP 1
#define HAVE_USELOCALE 1
#define HAVE_NEWLOCALE 1
#define HAVE_XLOCALE_H 0
EOF

DEPS=(
  glib-2.0
  gobject-2.0
  gio-2.0
  gio-unix-2.0
  gtk+-3.0
  gdk-3.0
  gdk-pixbuf-2.0
  cairo
  accountsservice
  libsystemd
  libudev
  gudev-1.0
  libseccomp
  xrandr
  x11
  xkbregistry
  gsettings-desktop-schemas
)

CFLAGS=(
  -O2 -fPIC -Wall -Wextra
  -Wno-unused-parameter -Wno-deprecated-declarations -Wno-missing-field-initializers
  -DGDK_DISABLE_DEPRECATION_WARNINGS
  -DGTK_DISABLE_DEPRECATION_WARNINGS
  -DFD_DESKTOP_USE_UNSTABLE_API
  -DGNOME_DESKTOP_USE_UNSTABLE_API
  -DG_LOG_DOMAIN='"FoundDesktop"'
  -I"$WORK"
  -I"$SRC_DIR"
  -I"$SRC_DIR/gd"
  $(pkg-config --cflags "${DEPS[@]}")
)

LIBS=(
  $(pkg-config --libs "${DEPS[@]}")
  -lm -lrt
)

SRCS=(
  "$SRC_DIR/found-desktop-utils.c"
  "$SRC_DIR/found-desktop-environment.c"
  "$SRC_DIR/fd-dmi.c"
  "$SRC_DIR/fd-login.c"
  "$SRC_DIR/fd-user.c"
  "$SRC_DIR/fd-idle-action-settings.c"
  "$SRC_DIR/fd-panel-launchers.c"
  "$SRC_DIR/fd-bg-settings.c"
  "$SRC_DIR/fd-session.c"
  "$SRC_DIR/fd-rr-labeler.c"
  "$SRC_DIR/fd-rr-legacy.c"
  "$SRC_DIR/gd/fd-bg.c"
  "$SRC_DIR/gd/fd-bg-crossfade.c"
  "$SRC_DIR/gd/fd-bg-slide-show.c"
  "$SRC_DIR/gd/fd-datetime-source.c"
  "$SRC_DIR/gd/fd-desktop-thumbnail.c"
  "$SRC_DIR/gd/fd-desktop-thumbnail-script.c"
  "$SRC_DIR/gd/fd-idle-monitor.c"
  "$SRC_DIR/gd/fd-languages.c"
  "$SRC_DIR/gd/fd-pnp-ids.c"
  "$SRC_DIR/gd/fd-rr.c"
  "$SRC_DIR/gd/fd-rr-config.c"
  "$SRC_DIR/gd/fd-rr-output-info.c"
  "$SRC_DIR/gd/fd-systemd.c"
  "$SRC_DIR/gd/fd-wall-clock.c"
  "$SRC_DIR/gd/fd-xkb-info.c"
  "$WORK/meta-dbus-xrandr.c"
  "$WORK/meta-dbus-idle-monitor.c"
)

OBJS=()
for s in "${SRCS[@]}"; do
  obj="$WORK/$(basename "$s" .c).o"
  gcc "${CFLAGS[@]}" -c "$s" -o "$obj"
  OBJS+=("$obj")
done

mkdir -p "$(dirname "$OUT_LIB")"
gcc -shared -Wl,-soname,libfound-desktop-4.so.0 "${OBJS[@]}" "${LIBS[@]}" -o "$OUT_LIB"
chmod 0644 "$OUT_LIB"
