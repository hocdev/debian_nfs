#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK_DIR="${ROOT_DIR}/build"
OUT_DIR="${ROOT_DIR}/out"
REPO_DIR="${ROOT_DIR}/.lb-repo"
CACHE_DIR="${ROOT_DIR}/.lb-cache"

rm -rf "${REPO_DIR}"
mkdir -p "${OUT_DIR}" "${CACHE_DIR}" "${REPO_DIR}/pool/main"

# Stage local APT repository from repo/pool/main (if present) + build/debs (built from src/)
if compgen -G "${ROOT_DIR}/repo/pool/main/*.deb" > /dev/null; then
    cp -f "${ROOT_DIR}/repo/pool/main/"*.deb "${REPO_DIR}/pool/main/"
fi
if compgen -G "${ROOT_DIR}/build/debs/*.deb" > /dev/null; then
    for deb in "${ROOT_DIR}/build/debs/"*.deb; do
        case "${deb##*/}" in
            fcitx5-*) continue ;;
        esac
        cp -f "$deb" "${REPO_DIR}/pool/main/"
    done
fi
if ! compgen -G "${REPO_DIR}/pool/main/*.deb" > /dev/null; then
    echo "ERROR: No .deb packages found in repo/pool/main or build/debs" >&2
    exit 1
fi

# Fetch the vendor browser for this build without committing its binary package.
bash "${ROOT_DIR}/live-build/download-chrome.sh" "${REPO_DIR}/pool/main"

# Build APT repository metadata for local VOS packages
cd "${REPO_DIR}"
: > /tmp/vos.override
for deb in pool/main/*.deb; do
    pkg="$(dpkg-deb -f "$deb" Package)"
    prio="$(dpkg-deb -f "$deb" Priority)"
    sect="$(dpkg-deb -f "$deb" Section)"
    printf "%s\t%s\t%s\n" "${pkg}" "${prio:-optional}" "${sect:-misc}" >> /tmp/vos.override
done
dpkg-scanpackages --multiversion pool/main /tmp/vos.override > Packages
rm -f /tmp/vos.override
gzip -9c Packages > Packages.gz
apt-ftparchive \
  -o APT::FTPArchive::Release::Origin="VOS" \
  -o APT::FTPArchive::Release::Label="VOS" \
  release . > Release

# Serve local APT repo over HTTP so live-build chroot apt-get resolves all dependencies cleanly
python3 -m http.server 18123 --bind 127.0.0.1 --directory "${REPO_DIR}" >/tmp/vos-apt-http.log 2>&1 &
HTTP_PID=$!
cleanup() {
    kill "${HTTP_PID}" >/dev/null 2>&1 || true
    rm -rf "${REPO_DIR}" >/dev/null 2>&1 || true
    if [ -d "${WORK_DIR}/cache" ]; then
        # Pack bootstrap rootfs as root so actions/cache preserves uid/gid, setuid, and /tmp 1777
        if [ -d "${WORK_DIR}/cache/bootstrap" ]; then
            tar --numeric-owner --zstd -cpf "${WORK_DIR}/cache/bootstrap.tar.zst.tmp" -C "${WORK_DIR}/cache" bootstrap \
              && mv -f "${WORK_DIR}/cache/bootstrap.tar.zst.tmp" "${WORK_DIR}/cache/bootstrap.tar.zst" \
              || rm -f "${WORK_DIR}/cache/bootstrap.tar.zst.tmp"
            rm -rf "${WORK_DIR}/cache/bootstrap"
        fi
        rm -rf "${CACHE_DIR}"
        mv "${WORK_DIR}/cache" "${CACHE_DIR}" || true
    fi
    if [ -d "${CACHE_DIR}" ]; then
        chown -R "$(stat -c '%u:%g' "${ROOT_DIR}")" "${CACHE_DIR}" >/dev/null 2>&1 || true
        chmod -R u+rwX,go+rX "${CACHE_DIR}" >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT

for _ in $(seq 1 30); do
    if python3 -c "import urllib.request; urllib.request.urlopen('http://127.0.0.1:18123/Release', timeout=1)" >/dev/null 2>&1; then
        break
    fi
    sleep 0.2
done

rm -rf "${WORK_DIR}"
mkdir -p "${WORK_DIR}"
if [ -d "${CACHE_DIR}" ] && [ "$(ls -A "${CACHE_DIR}" 2>/dev/null || true)" ]; then
    # Purge local VOS packages and local repo indices from cache so updated .deb files & hashes are always used
    find "${CACHE_DIR}" -type f \( \
        -name "*127.0.0.1*" \
        -o -name "found-*" -o -name "libfound-*" -o -name "mutter*" -o -name "libmutter-6-0*" \
        -o -name "gir1.2-mutter-6*" -o -name "nemo*" -o -name "libnemo-*" -o -name "gir1.2-nemo-*" \
        -o -name "libxapp1*" -o -name "xapps-common*" -o -name "gir1.2-xapp-1.0*" \
        -o -name "vos-*" -o -name "cdos-*" \
        -o -name "fcitx5-pinyin*" -o -name "fcitx5-chinese-addons-data*" \
        -o -name "fcitx5-module-chttrans*" -o -name "fcitx5-module-fullwidth*" \
        -o -name "fcitx5-module-pinyinhelper*" -o -name "fcitx5-module-punctuation*" \
        -o -name "google-chrome-stable*" \
    \) -delete || true
    mv "${CACHE_DIR}" "${WORK_DIR}/cache"
    if [ -f "${WORK_DIR}/cache/bootstrap.tar.zst" ]; then
        rm -rf "${WORK_DIR}/cache/bootstrap"
        tar --numeric-owner --zstd -xpf "${WORK_DIR}/cache/bootstrap.tar.zst" -C "${WORK_DIR}/cache" \
          || rm -rf "${WORK_DIR}/cache/bootstrap"
        rm -f "${WORK_DIR}/cache/bootstrap.tar.zst"
    fi
fi

cp -a "${ROOT_DIR}/live-build/config" "${WORK_DIR}/config"
chmod +x "${WORK_DIR}/config/hooks/live/"*.hook.chroot

# Protect only the packages supplied by VOS from replacement by Debian updates.
APT_PREFS_DIR="${WORK_DIR}/config/includes.chroot/etc/apt/preferences.d"
mkdir -p "${APT_PREFS_DIR}"
VOS_PACKAGES="$(awk '/^Package: / && $2 != "google-chrome-stable" { print $2 }' "${REPO_DIR}/Packages" | sort -u | paste -sd ' ' -)"
printf 'Package: %s\nPin: release o=Debian\nPin-Priority: -1\n' "${VOS_PACKAGES}" \
    > "${APT_PREFS_DIR}/vos-protected-packages.pref"

# Build isolated libgoa stubs so found-control-center (libsoup-2.4) does not pull Debian 12 libsoup-3.0
COMPAT_GOA_DIR="${WORK_DIR}/config/includes.chroot/usr/lib/found-control-center-compat"
mkdir -p "${COMPAT_GOA_DIR}"
cat > "${WORK_DIR}/goa_stub.c" <<'EOF'
#include <glib-object.h>
GType goa_provider_get_type(void) { return g_object_get_type(); }
void goa_account_call_remove(void) {}
gboolean goa_account_call_remove_finish(void) { return FALSE; }
gboolean goa_account_call_remove_sync(void) { return FALSE; }
const gchar *goa_account_get_id(void) { return NULL; }
gboolean goa_account_get_is_locked(void) { return FALSE; }
const gchar *goa_account_get_presentation_identity(void) { return NULL; }
gpointer goa_account_get_provider_icon(void) { return NULL; }
const gchar *goa_account_get_provider_name(void) { return NULL; }
const gchar *goa_account_get_provider_type(void) { return NULL; }
GList *goa_client_get_accounts(void) { return NULL; }
gpointer goa_client_new_sync(void) { return NULL; }
gpointer goa_object_peek_account(void) { return NULL; }
gpointer goa_provider_add_account(void) { return NULL; }
void goa_provider_get_all(void) {}
gboolean goa_provider_get_all_finish(void) { return FALSE; }
gpointer goa_provider_get_for_provider_type(void) { return NULL; }
guint goa_provider_get_provider_features(void) { return 0; }
gpointer goa_provider_get_provider_icon(void) { return NULL; }
const gchar *goa_provider_get_provider_name(void) { return NULL; }
void goa_provider_show_account(void) {}
EOF
gcc -shared -fPIC -Wl,-soname,libgoa-1.0.so.0 "${WORK_DIR}/goa_stub.c" $(pkg-config --cflags --libs gobject-2.0) -o "${COMPAT_GOA_DIR}/libgoa-1.0.so.0"
gcc -shared -fPIC -Wl,-soname,libgoa-backend-1.0.so.1 "${WORK_DIR}/goa_stub.c" $(pkg-config --cflags --libs gobject-2.0) -o "${COMPAT_GOA_DIR}/libgoa-backend-1.0.so.1"
rm -f "${WORK_DIR}/goa_stub.c"

cd "${WORK_DIR}"

lb clean --binary || true
rm -rf "${WORK_DIR}/chroot" "${WORK_DIR}/binary" "${WORK_DIR}/.build"

lb config \
  --mode debian \
  --distribution bookworm \
  --archive-areas "main contrib non-free non-free-firmware" \
  --debian-installer none \
  --architectures amd64 \
  --linux-flavours amd64 \
  --cache true \
  --cache-indices true \
  --cache-packages true \
  --cache-stages "bootstrap" \
  --bootappend-live "boot=live components quiet splash video=800x600 locales=en_US.UTF-8,vi_VN.UTF-8" \
  --iso-application "VOS" \
  --iso-preparer "VOS" \
  --iso-publisher "VOS" \
  --iso-volume "VOS" \
  --memtest none \
  --checksums sha256 \
  --zsync false

bash "${ROOT_DIR}/live-build/run-live-build.sh" build

# Check the on-media APT index that Debian Calamares uses for offline installs.
MEDIA_PACKAGES="${WORK_DIR}/binary/dists/bookworm/main/binary-amd64/Packages"
for package in grub-efi-amd64 grub-pc cryptsetup-initramfs cryptsetup keyutils; do
    if ! grep -Fxq "Package: ${package}" "${MEDIA_PACKAGES}"; then
        echo "ERROR: Offline installer package missing from the ISO: ${package}" >&2
        exit 1
    fi
done

ISO_FILE="$(ls -1 "${WORK_DIR}"/*.iso | head -n 1)"
if [ -z "${ISO_FILE}" ]; then
    echo "ERROR: No ISO produced by live-build"
    exit 1
fi

OUT_ISO="${OUT_DIR}/vos-desktop-amd64.iso"
mv -f "${ISO_FILE}" "${OUT_ISO}"
(cd "${OUT_DIR}" && sha256sum "$(basename "${OUT_ISO}")" > "$(basename "${OUT_ISO}").sha256")
ls -lh "${OUT_DIR}"

# The ISO and checksum are already exported. Keep the reusable build cache.
lb clean --chroot --binary
