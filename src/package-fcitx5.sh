#!/bin/bash
set -euo pipefail
export LC_ALL=C.UTF-8

stage=$1
output=$2
multiarch=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
lib="$stage/usr/lib/$multiarch"
export LD_LIBRARY_PATH="$lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
chmod 0755 "$stage"
mkdir -p "$stage/DEBIAN"

# The component libraries are shipped together. Record the distro packages
# providing their remaining direct ELF dependencies.
depends=$(python3 - "$stage" <<'PY'
import re
import subprocess
import sys
from pathlib import Path

stage = Path(sys.argv[1])
packages = {"im-config"}
for elf in stage.rglob("*"):
    if elf.is_symlink() or not elf.is_file():
        continue
    with elf.open("rb") as contents:
        if contents.read(4) != b"\x7fELF":
            continue
    dynamic = subprocess.check_output(["readelf", "-d", elf], text=True)
    rpath = re.search(r"\((?:RPATH|RUNPATH)\).*\[([^\]]+)\]", dynamic)
    if rpath is not None:
        entries = rpath.group(1).split(":")
        runtime = [entry for entry in entries if not Path(entry).is_relative_to(stage)]
        if entries != runtime:
            args = ["--set-rpath", ":".join(runtime)] if runtime else ["--remove-rpath"]
            subprocess.run(["patchelf", *args, elf], check=True)
    needed = set(re.findall(r"\(NEEDED\).*\[([^\]]+)\]", dynamic))
    if not needed:
        continue
    linked = subprocess.check_output(["ldd", elf], text=True)
    for soname in needed:
        match = re.search(r"^\s*" + re.escape(soname) + r"\s+=>\s+(/\S+)", linked, re.M)
        if match is None:
            match = re.search(r"^\s*(/\S+/" + re.escape(soname) + r")\s+\(", linked, re.M)
        if match is None:
            raise SystemExit(f"{elf} has an unresolved dependency: {soname}")
        path = Path(match.group(1))
        if path.is_relative_to(stage):
            continue
        candidates = [str(path), str(path.resolve())]
        candidates += [p.removeprefix("/usr") for p in candidates if p.startswith("/usr/lib/")]
        for candidate in candidates:
            owner = subprocess.run(["dpkg-query", "-S", candidate], text=True, capture_output=True)
            if owner.returncode == 0:
                packages.add(owner.stdout.split(":")[0])
                break
        else:
            raise SystemExit(f"No Debian package owns {path}")
print(", ".join(sorted(packages)))
PY
)

rm -rf "$stage/usr/include" "$lib/cmake" "$lib/pkgconfig" "$stage/usr/share/pkgconfig"
find "$lib" -maxdepth 1 -type l -name '*.so' -delete
cat >"$stage/DEBIAN/control" <<EOF
Package: fcitx5
Version: 5.1.25-1+vos2
Architecture: $(dpkg-architecture -qDEB_HOST_ARCH)
Maintainer: VOS Desktop
Section: utils
Priority: optional
Depends: $depends
Provides: fcitx5-pinyin (= 5.1.16), fcitx5-config-qt (= 5.0.16), fcitx5-modules, fcitx5-data, fcitx5-frontend-gtk2, fcitx5-frontend-gtk3, fcitx5-frontend-qt5, libxcb-imdkit1 (= 1.0.9)
Conflicts: fcitx, fcitx-bin, fcitx5-pinyin, fcitx5-config-qt, fcitx5-modules, fcitx5-data, fcitx5-frontend-gtk2, fcitx5-frontend-gtk3, fcitx5-frontend-qt5, libxcb-imdkit1
Replaces: fcitx5-pinyin, fcitx5-config-qt, fcitx5-modules, fcitx5-data, fcitx5-frontend-gtk2, fcitx5-frontend-gtk3, fcitx5-frontend-qt5, libxcb-imdkit1
Description: Fcitx 5 input framework with offline Pinyin for VOS
 Includes the X11 input framework, LibIME, Pinyin, GTK and Qt frontends,
 and the Qt configuration tool.
EOF

dpkg-deb --root-owner-group --build "$stage" "$output/fcitx5_5.1.25-1+vos2_$(dpkg-architecture -qDEB_HOST_ARCH).deb"
