#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
SRC_ROOT="$REPO_ROOT/src"
TASKBAR_DIR="$SRC_ROOT/found-desktop/taskbar"
OUT_DIR="$REPO_ROOT/build/debs"

source "$SCRIPT_DIR/branding.env"
mkdir -p "$OUT_DIR"

build_found_control_center() (
  local source_dir="$1/src"
  local stage="$2"
  local work
  work=$(mktemp -d)
  trap 'rm -rf -- "$work"' EXIT

  local original="${FOUND_CONTROL_CENTER_ORIGINAL_DIR:-$work/original}"
  if [ -z "${FOUND_CONTROL_CENTER_ORIGINAL_DIR:-}" ]; then
    local original_commit="edc53ec75e2f4a5703fed53580c298d933f3673b"
    local relative=usr/bin/found-control-center
    mkdir -p "$original/$(dirname "$relative")"
    if ! git -c safe.directory="$REPO_ROOT" -C "$REPO_ROOT" cat-file blob \
      "$original_commit:src/found-control-center/$relative" > "$original/$relative"; then
      echo "Found Control Center requires Git commit $original_commit or FOUND_CONTROL_CENTER_ORIGINAL_DIR." >&2
      exit 1
    fi
  fi

  gcc -std=c11 -O2 -Wall -Wextra -Werror \
    $(pkg-config --cflags glib-2.0) "$source_dir/found-control-center-elf.c" \
    $(pkg-config --libs glib-2.0) -o "$work/found-control-center-elf" || exit 1
  "$work/found-control-center-elf" "$original" "$stage" "$source_dir"
)

build_c_executable() {
  local source_file="$1"
  local executable="$2"
  shift 2

  local cflags=() libs=()
  if [ "$#" -gt 0 ]; then
    local flags
    flags=$(pkg-config --cflags "$@")
    read -r -a cflags <<< "$flags"
    flags=$(pkg-config --libs "$@")
    read -r -a libs <<< "$flags"
  fi

  mkdir -p "$(dirname "$executable")"
  gcc -std=gnu11 -O2 -Wall -Wextra -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
    "${cflags[@]}" "$source_file" "${libs[@]}" -o "$executable"
}

build_pkg_from_src() (
  local name="$1"
  local deb_file="$2"
  local out_deb="$OUT_DIR/$deb_file"
  local src_dir="$SRC_ROOT/$name"
  local stage
  stage=$(mktemp -d) || return 1
  trap 'rm -rf -- "$stage"' EXIT
  cp -a "$src_dir/." "$stage/" || return 1
  local built_path=""
  case "$name" in
    libfound-gtk3) built_path=usr/lib/x86_64-linux-gnu/libfound-gtk3.so.0.0.0 ;;
    nemo-share) built_path=usr/lib/x86_64-linux-gnu/nemo/extensions-3.0/libnemo-share.so ;;
    vos-installer) built_path=usr/bin/vos-installer ;;
  esac
  if [[ -n "$built_path" ]]; then
    make -C "$stage/src" clean || return 1
    make -C "$stage/src" all || return 1
    install -D -s -m 755 "$stage/src/${built_path##*/}" "$stage/$built_path" || return 1
  fi
  rm -rf "$stage/src" "$stage/taskbar"
  # Preserve upstream catalogs in src, while installed UI uses the VOS locale.
  rm -f "$stage"/usr/share/locale/zh{,_*}/LC_MESSAGES/*.mo
  case "$name" in
    found-control-center)
      build_found_control_center "$src_dir" "$stage"
      bash "$src_dir/src/search-provider/build.sh" \
        "$stage/usr/libexec/gnome-control-center-search-provider"
      build_c_executable "$src_dir/src/cc-remote-login-helper.c" \
        "$stage/usr/libexec/cc-remote-login-helper" gio-2.0
      build_c_executable "$src_dir/src/gnome-control-center-print-renderer.c" \
        "$stage/usr/libexec/gnome-control-center-print-renderer" gtk+-3.0 epoxy
      ;;
    found-session)
      local properties="$src_dir/src/properties"
      gcc -std=gnu11 -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -Wno-deprecated-declarations \
        -I"$src_dir/src" -I"$properties" -DHAVE_CONFIG_H -DVERSION=PACKAGE_VERSION \
        -DGTKBUILDER_DIR='"/usr/share/cdos-session"' \
        $(pkg-config --cflags gtk+-3.0) "$properties"/*.c $(pkg-config --libs gtk+-3.0) \
        -o "$stage/usr/bin/cdos-session-properties" || return 1
      build_c_executable "$src_dir/src/cdos-session-inhibit.c" \
        "$stage/usr/bin/cdos-session-inhibit" gio-2.0
      build_c_executable "$src_dir/src/cdos-session-quit.c" \
        "$stage/usr/bin/cdos-session-quit" gio-2.0
      local acceleration="$src_dir/src/acceleration"
      local session_libexec="$stage/usr/lib/cdos-session"
      bash "$src_dir/src/session-binary/build.sh" "$session_libexec/cdos-session-binary" \
        "$SRC_ROOT/libfound-gtk3/src" || return 1
      gcc -std=gnu11 -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -Wno-deprecated-declarations \
        -I"$src_dir/src" $(pkg-config --cflags gtk+-3.0 gdk-x11-3.0) \
        "$src_dir/src/fail-dialog/gsm-fail-whale-dialog.c" $(pkg-config --libs gtk+-3.0 gdk-x11-3.0) \
        -o "$session_libexec/cdos-session-failed" || return 1
      local helper
      for helper in check-accelerated check-accelerated-gl-helper check-accelerated-gles-helper; do
        local -a acceleration_deps
        case "$helper" in
          check-accelerated) acceleration_deps=(gtk+-3.0 x11 epoxy) ;;
          check-accelerated-gl-helper) acceleration_deps=(glib-2.0 x11 xcomposite gl) ;;
          check-accelerated-gles-helper) acceleration_deps=(gtk+-3.0 x11 egl glesv2) ;;
        esac
        gcc -std=gnu11 -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -I"$src_dir/src" \
          -DLIBEXECDIR='"/usr/lib/cdos-session"' -DPKGDATADIR='"/usr/share/cdos-session"' \
          $(pkg-config --cflags "${acceleration_deps[@]}") "$acceleration/cdos-session-$helper.c" \
          $(pkg-config --libs "${acceleration_deps[@]}") -o "$session_libexec/cdos-session-$helper" || return 1
      done
      ;;
    vos-compat-libs)
      local compat_libdir="$stage/usr/lib/x86_64-linux-gnu"
      bash "$src_dir/src/openssl-1.1/build.sh" "$compat_libdir" || return 1
      bash "$src_dir/src/openssl-padlock/build.sh" "$compat_libdir/engines-1.1/padlock.so" \
        "$compat_libdir/libcrypto.so.1.1" || return 1
      bash "$src_dir/src/openssl-afalg/build.sh" "$compat_libdir/engines-1.1/afalg.so" \
        "$compat_libdir/libcrypto.so.1.1" || return 1
      bash "$src_dir/src/icu67-data/build.sh" "$compat_libdir/libicudata.so.67.1" || return 1
      bash "$src_dir/src/icu67/build.sh" "$compat_libdir" || return 1
      bash "$src_dir/src/tracker/build.sh" "$compat_libdir" || return 1
      bash "$src_dir/src/libbfd/build.sh" "$stage/usr/lib/x86_64-linux-gnu/libbfd-2.35.2-system.so" || return 1
      bash "$src_dir/src/libcroco/build.sh" "$stage/usr/lib/x86_64-linux-gnu/libcroco-0.6.so.3.0.1" || return 1
      bash "$src_dir/src/libwacom/build.sh" "$stage/usr/lib/x86_64-linux-gnu/libwacom.so.2.6.1" || return 1
      bash "$src_dir/src/geocode/build.sh" "$stage/usr/lib/x86_64-linux-gnu/libgeocode-glib.so.0.0.0" || return 1
      bash "$src_dir/src/gnome-desktop/build.sh" "$stage/usr/lib/x86_64-linux-gnu/libgnome-desktop-3.so.19.0.10" || return 1
      ;;
    found-settings-daemon)
      build_c_executable "$src_dir/src/mem-usage.c" "$stage/usr/bin/mem-usage" || return 1
      make -B -C "$src_dir/src" DESTDIR="$stage" \
        FOUND_DESKTOP_LIBRARY="$found_desktop_libdir/libfound-desktop-4.so.0.0.0" || return 1
      ;;
    libnemo-extension1)
      bash "$src_dir/src/build.sh" "$stage/usr/lib/x86_64-linux-gnu/libnemo-extension.so.1.4.0" || return 1
      ;;
    libxapp1)
      bash "$src_dir/src/build.sh" "$stage" || return 1
      ;;
    nemo)
      local hover_lib="libvos-nemo-desktop-style.so.0"
      local nemo_libdir="$stage/usr/lib/x86_64-linux-gnu"
      mkdir -p "$nemo_libdir" || return 1
      bash "$src_dir/src/dialogs/build.sh" "$stage/usr/bin" "$nemo_dependency_libdir" || return 1
      gcc -O2 -Wall -Wextra -fPIC -shared -Wl,-z,defs -Wl,-soname,"$hover_lib" \
        $(pkg-config --cflags gtk+-3.0) "$src_dir/src/nemo-desktop-hover.c" "$src_dir/src/nemo-desktop-menu.c" \
        $(pkg-config --libs gtk+-3.0) -ldl -o "$nemo_libdir/$hover_lib" || return 1
      patchelf --add-needed "$hover_lib" "$stage/usr/bin/nemo-desktop" || return 1
      if [ "$(patchelf --print-needed "$stage/usr/bin/nemo-desktop" | head -n 1)" != "$hover_lib" ]; then
        echo "ERROR: $hover_lib must be loaded before GTK" >&2
        return 1
      fi
      bash "$src_dir/src/autorun/build.sh" "$stage/usr/bin/nemo-autorun-software" || return 1
      bash "$src_dir/src/extensions-list/build.sh" \
        "$nemo_libdir/nemo/nemo-extensions-list" "$SRC_ROOT/libnemo-extension1/src" || return 1
      build_c_executable "$src_dir/src/mount-smb.c" "$stage/usr/bin/mount-smb" gio-2.0 || return 1
      build_c_executable "$src_dir/src/nemo-convert-metadata.c" \
        "$stage/usr/lib/x86_64-linux-gnu/nemo/nemo-convert-metadata" gio-2.0 libxml-2.0 || return 1
      ;;
    libmutter-6-0)
      bash "$src_dir/src/mutter/build.sh" "$stage/usr/lib/x86_64-linux-gnu/mutter-6" || return 1
      ;;
    mutter)
      build_c_executable "$src_dir/src/mutter-restart-helper.c" \
        "$stage/usr/libexec/mutter-restart-helper" x11 xcomposite || return 1
      bash "$src_dir/src/wm/build.sh" "$stage" "$mutter_libdir" || return 1
      ;;
    found-desktop)
      build_c_executable "$src_dir/src/apt-tools-clear.c" "$stage/usr/bin/apt-tools-clear" glib-2.0 || return 1
      build_c_executable "$src_dir/src/apt-tools-remove.c" "$stage/usr/bin/apt-tools-remove" gio-unix-2.0 gtk+-3.0 || return 1
      build_c_executable "$src_dir/src/found-desktop-settings.c" "$stage/usr/bin/found-desktop-settings" gio-2.0 || return 1
      build_c_executable "$src_dir/src/found-screensaver.c" "$stage/usr/bin/found-screensaver" gio-2.0 || return 1
      build_c_executable "$src_dir/src/found-nm-dialogs.c" "$stage/usr/bin/found-nm-dialogs" libnm libnma gtk+-3.0 || return 1
      mkdir -p "$stage/usr/libexec"
      gcc -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -fstack-protector-strong \
        -D_FORTIFY_SOURCE=2 -Wl,--allow-shlib-undefined \
        -Wl,-rpath,/usr/lib/x86_64-linux-gnu/mutter-6:/usr/lib/x86_64-linux-gnu/found-desktop \
        $(pkg-config --cflags gio-2.0) "$src_dir/src/cdos-user-verify.c" \
        "$found_desktop_libdir/libfound-desktop-4.so.0.0.0" \
        $(pkg-config --libs gio-2.0) -lpam -o "$stage/usr/libexec/cdos-user-verify" || return 1
      local launcher_lib="libcdos-panel-launchers.so.0"
      local desktop_libdir="$stage/usr/lib/x86_64-linux-gnu/found-desktop"
      bash "$src_dir/src/gvc/build.sh" "$desktop_libdir/libgvc.so" || return 1
      bash "$src_dir/src/st/build.sh" "$desktop_libdir/libst-1.0.so" \
        "$mutter_libdir" "$SRC_ROOT/vos-compat-libs/src/libcroco" || return 1
      bash "$src_dir/src/cdos-desktop-recovery/build.sh" "$desktop_libdir/libcdos-desktop.so" "$mutter_libdir" "$found_desktop_libdir" || return 1
      gcc -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -fstack-protector-strong \
        -D_FORTIFY_SOURCE=2 -rdynamic -Wl,--allow-shlib-undefined \
        -Wl,-rpath,/usr/lib/x86_64-linux-gnu/mutter-6:/usr/lib/x86_64-linux-gnu/found-desktop \
        $(pkg-config --cflags gio-2.0 atk-bridge-2.0) "$src_dir/src/cdos-desktop.c" \
        "$desktop_libdir/libcdos-desktop.so" "$mutter_libdir/libmutter-6.so.0.0.0" \
        "$mutter_libdir/mutter-6/libmutter-clutter-6.so.0.0.0" \
        $(pkg-config --libs gio-2.0 atk-bridge-2.0) -o "$stage/usr/bin/cdos-desktop" || return 1
      # Put the source implementation first in the shell's ELF lookup order.
      gcc -O2 -fPIC -shared -Wl,-z,defs -Wl,-soname,"$launcher_lib" \
        $(pkg-config --cflags gio-unix-2.0 gtk+-3.0) \
        "$TASKBAR_DIR/panel-launchers-directory.c" "$TASKBAR_DIR/app-button-style.c" \
        "$TASKBAR_DIR/calendar-labels.c" \
        $(pkg-config --libs gtk+-3.0) -ldl -o "$desktop_libdir/$launcher_lib"
      chmod 0644 "$desktop_libdir/$launcher_lib"
      patchelf --add-needed "$launcher_lib" "$stage/usr/bin/cdos-desktop"
      local first_needed
      first_needed=$(patchelf --print-needed "$stage/usr/bin/cdos-desktop")
      if [ "${first_needed%%$'\n'*}" != "$launcher_lib" ]; then
        echo "ERROR: $launcher_lib must be the first dependency of cdos-desktop" >&2
        return 1
      fi
      ;;
    libfound-desktop-4)
      bash "$src_dir/src/build.sh" "$stage/usr/lib/x86_64-linux-gnu/libfound-desktop-4.so.0.0.0" || return 1
      ;;
  esac
  if [ -f "$stage/case_collisions.list" ]; then
    while IFS=$'\t' read -r orig_rel stored_rel; do
      [ -z "$orig_rel" ] && continue
      mkdir -p "$stage/$(dirname "$orig_rel")"
      mv "$stage/$stored_rel" "$stage/$orig_rel"
    done < "$stage/case_collisions.list"
    rm -rf "$stage/_case_collisions" "$stage/case_collisions.list"
  fi
  if [ -f "$stage/symlinks.list" ]; then
    while IFS=$'\t' read -r link_rel link_target; do
      [ -z "$link_rel" ] && continue
      mkdir -p "$stage/$(dirname "$link_rel")"
      ln -sfn "$link_target" "$stage/$link_rel"
    done < "$stage/symlinks.list"
    rm -f "$stage/symlinks.list"
  fi
  find "$stage" -type d -exec chmod 0755 {} +
  chmod 0755 "$stage/DEBIAN"
  for s in preinst postinst prerm postrm; do
    [ -f "$stage/DEBIAN/$s" ] && chmod 0755 "$stage/DEBIAN/$s" || true
  done
  for d in usr/bin usr/sbin usr/libexec; do
    if [ -d "$stage/$d" ]; then
      find "$stage/$d" -type f -exec chmod 0755 {} +
    fi
  done
  python3 - "$stage" <<'PY'
import os, sys

stage = sys.argv[1]
debian_dir = os.path.join(stage, "DEBIAN")
for root, _, files in os.walk(stage):
    if root == debian_dir or root.startswith(debian_dir + os.sep):
        continue
    for name in files:
        path = os.path.join(root, name)
        if os.path.islink(path):
            continue
        try:
            with open(path, "rb") as f:
                magic = f.read(4)
        except OSError:
            continue
        if magic == b"\x7fELF" or magic.startswith(b"#!"):
            if name.endswith(".so") or ".so." in name:
                continue
            os.chmod(path, 0o755)
PY

  local -a size_dirs=()
  for d in usr etc lib var opt; do
    [ -d "$stage/$d" ] && size_dirs+=("$stage/$d")
  done
  local installed_kb=0
  if [ "${#size_dirs[@]}" -gt 0 ]; then
    installed_kb=$(du -sk "${size_dirs[@]}" | awk '{sum+=$1} END{print sum}')
  fi

  sed -i -e "s|^Maintainer:.*|Maintainer: $MAINTAINER_NAME <$MAINTAINER_EMAIL>|" \
         -e "s|^Installed-Size:.*|Installed-Size: $installed_kb|" \
         "$stage/DEBIAN/control"

  dpkg-deb --root-owner-group --build "$stage" "$out_deb"
)

echo "=== 2. Building packages from src/ ==="
mutter_deb=libmutter-6-0_3.36.11-m38+1vos5_amd64.deb
found_desktop_lib_deb=libfound-desktop-4_4.0.10-m1+2vos5_amd64.deb
build_pkg_from_src "libmutter-6-0" "$mutter_deb"
build_pkg_from_src "libfound-desktop-4" "$found_desktop_lib_deb"
mutter_stage=$(mktemp -d)
trap 'rm -rf -- "$mutter_stage"' EXIT
dpkg-deb -x "$OUT_DIR/$mutter_deb" "$mutter_stage"
mutter_libdir="$mutter_stage/usr/lib/x86_64-linux-gnu"
dpkg-deb -x "$OUT_DIR/$found_desktop_lib_deb" "$mutter_stage/found-desktop-dependency"
found_desktop_libdir="$mutter_stage/found-desktop-dependency/usr/lib/x86_64-linux-gnu"
build_pkg_from_src "found-desktop"              "found-desktop_4.0.5-m117+1vos5_amd64.deb"
build_pkg_from_src "found-desktop-common"       "found-desktop-common_4.0.5-m117+1vos5_all.deb"
build_pkg_from_src "found-desktop-environment"  "found-desktop-environment_4.0.6-m1+1vos5_all.deb"
build_pkg_from_src "found-ui-scaling"           "found-ui-scaling_1.0.0-m1+1vos5_all.deb"
build_pkg_from_src "found-livecd-customization" "found-livecd-customization_1.0.0-1+0vos5_amd64.deb"
build_pkg_from_src "vos-custom-jjw"             "vos-custom-jjw_1.0.1-m5+1vos5_all.deb"
build_pkg_from_src "cdos-plymouth-theme-voslogo" "cdos-plymouth-theme-voslogo_2.11-m13+1vos5_all.deb"
build_pkg_from_src "found-gsettings-schemas"    "found-gsettings-schemas_4.0.1-m5+1vos5_all.deb"
build_pkg_from_src "libfound-desktop-data"      "libfound-desktop-data_4.0.10-m1+2vos5_all.deb"
build_pkg_from_src "libfound-gtk-data"          "libfound-gtk-data_4.0.0-m3+1vos5_all.deb"
build_pkg_from_src "found-themes"               "found-themes_4.0.6-m4+1vos5_all.deb"
build_pkg_from_src "found-session-common"       "found-session-common_3.22.7-m5+1vos5_all.deb"
build_pkg_from_src "mutter-common"              "mutter-common_3.36.11-m38+1vos5_all.deb"
build_pkg_from_src "nemo-data"                  "nemo-data_4.8.6-m262+1vos5_all.deb"
build_pkg_from_src "xapps-common"               "xapps-common_2.0.7-1+vos5_all.deb"
build_pkg_from_src "found-backgrounds"          "found-backgrounds_4.0.2-m3+1vos5_all.deb"
build_pkg_from_src "found-control-center-data"  "found-control-center-data_1_3.38.5-m120+1vos5_all.deb"
build_pkg_from_src "found-icon-theme"           "found-icon-theme_4.0.6-m10+1vos5_all.deb"
build_pkg_from_src "libfound-gtk3"              "libfound-gtk3_4.0.0-m3+1vos5_amd64.deb"
build_pkg_from_src "gir1.2-xapp-1.0"            "gir1.2-xapp-1.0_2.0.7-1+vos5_amd64.deb"
build_pkg_from_src "gir1.2-mutter-6"            "gir1.2-mutter-6_3.36.11-m38+1vos5_amd64.deb"
build_pkg_from_src "gir1.2-nemo-3.0"            "gir1.2-nemo-3.0_4.8.6-m262+1vos5_amd64.deb"
build_pkg_from_src "nemo-share"                 "nemo-share_3.2.0+2-m11+1vos5_amd64.deb"
build_pkg_from_src "libxapp1"                   "libxapp1_2.0.7-1+vos5_amd64.deb"
build_pkg_from_src "nemo-print"                 "nemo-print_1.0.5-m2+1vos5_amd64.deb"
build_pkg_from_src "mutter"                     "mutter_3.36.11-m38+1vos5_amd64.deb"
build_pkg_from_src "libnemo-extension1"         "libnemo-extension1_4.8.6-m262+1vos5_amd64.deb"
build_pkg_from_src "found-session"              "found-session_3.22.7-m5+1vos5_amd64.deb"
build_pkg_from_src "found-tools"                "found-tools_4.0.0-m18+1vos5_amd64.deb"
build_pkg_from_src "found-settings-daemon"      "found-settings-daemon_4.0.4-m19+1vos5_amd64.deb"
build_pkg_from_src "found-control-center"       "found-control-center_1_3.38.5-m120+1vos5_amd64.deb"
build_pkg_from_src "vos-compat-libs"            "vos-compat-libs_1.0+vos5_amd64.deb"
for dependency_deb in libfound-gtk3_4.0.0-m3+1vos5_amd64.deb libxapp1_2.0.7-1+vos5_amd64.deb vos-compat-libs_1.0+vos5_amd64.deb; do
  dpkg-deb -x "$OUT_DIR/$dependency_deb" "$mutter_stage/nemo-dependencies"
done
nemo_dependency_libdir="$mutter_stage/nemo-dependencies/usr/lib/x86_64-linux-gnu"
build_pkg_from_src "nemo"                       "nemo_4.8.6-m262+1vos5_amd64.deb"
build_pkg_from_src "found-icon-theme-dark"      "found-icon-theme-dark_4.0.6-m10+1vos5_all.deb"
build_pkg_from_src "vos-installer"              "vos-installer_1.0.0+1vos5_amd64.deb"

echo "=== 3. Built packages in $OUT_DIR ==="
ls -lh "$OUT_DIR"
