#!/bin/bash
set -euo pipefail

sources=$(cd "$(dirname "$0")" && pwd)
output=$(realpath "$1")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"

cp -a "$sources/fcitx" fcitx5-5.1.25
fetch() {
    local project=$1 version=$2 checksum=$3
    local archive="$project-$version.tar.zst"
    curl --fail --location --retry 3 -o "$archive" \
        "https://download.fcitx-im.org/fcitx5/$project/$archive"
    printf '%s  %s\n' "$checksum" "$archive" | sha256sum --check
    tar -xf "$archive"
}
fetch xcb-imdkit 1.0.9 74283bacef4d53655d3ddd6e3b969a787f77ee9d66b6ef256a2012a6ba2d1104
fetch libime 1.1.18 96e8a5c3800877a084263d712b37ee5364188e813d51e409078acb1c31a1f138
fetch fcitx5-gtk 5.1.8 30624b941effec61e45c6f3e7012ae819c9f8809e34ee8bc39eba9d237bf6b11
fetch fcitx5-qt 5.1.17 47e5ca4b93489b60e3f51c464b06c15bc9c2447d83a224c6709e5333f7a1df8a
fetch fcitx5-chinese-addons 5.1.16 348569662db6f694b05f5fc5522d686b305213f155f31876a1440436e03aec73
curl --fail --location --retry 3 -o fcitx5-configtool.tar.xz \
    https://deb.debian.org/debian/pool/main/f/fcitx5-configtool/fcitx5-configtool_5.0.16.orig.tar.xz
printf '%s\n' 'ee2bce5a65508b804ac8eb6b2ec06b200ed548e0ea830d2d01b956352bf4c81a  fcitx5-configtool.tar.xz' | sha256sum --check
tar -xf fcitx5-configtool.tar.xz

# Bookworm's GCC 12 lacks std::format and cannot lower the braced vector
# initializer inside the IBus frontend coroutine.
python3 - <<'PY'
from pathlib import Path

root = Path("fcitx5-5.1.25/src")
sources = list(root.rglob("*")) + list(Path("fcitx5-chinese-addons-5.1.16").rglob("*"))
for source in sources:
    if source.suffix not in (".h", ".cpp") or not source.is_file():
        continue
    text = source.read_text()
    if "#include <format>" not in text:
        continue
    header = "chrono.h" if source.name == "log.cpp" else "format.h"
    text = text.replace("#include <format>", f"#include <fmt/{header}>")
    for name in ("format", "vformat", "make_format_args", "format_string"):
        text = text.replace(f"std::{name}", f"fmt::{name}")
    source.write_text(text.replace("std::string(s.get())", "fmt::to_string(static_cast<fmt::string_view>(s))"))

monitor = root / "frontend/ibusfrontend/gnomeappmonitor.cpp"
text = monitor.read_text()
offset = text.rfind("        co_await", 0, text.index('"BecomeMonitor"'))
assert offset >= 0
rule_list = "std::vector<std::string>{replyRule_.rule(),\n                                                  getRunningAppRule_.rule()}"
assert text.count(rule_list) == 1
text = text[:offset] + ("        const std::vector<std::string> monitorRules{replyRule_.rule(),\n"
                        "                                                    getRunningAppRule_.rule()};\n") + text[offset:]
monitor.write_text(text.replace(rule_list, "monitorRules"))
PY

stage="$work/package"
multiarch=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
export LD_LIBRARY_PATH="$stage/usr/lib/$multiarch${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export CPLUS_INCLUDE_PATH="$stage/usr/include${CPLUS_INCLUDE_PATH:+:$CPLUS_INCLUDE_PATH}"
build() {
    local name=$1
    shift
    sed -i -E 's/^cmake_minimum_required\(VERSION 3\.(6\.0|8|12|13)\)/cmake_minimum_required(VERSION 3.16)/' "$name/CMakeLists.txt"
    cmake -GNinja -S "$name" -B "$name.build" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR="lib/$multiarch" \
        -DCMAKE_PREFIX_PATH="$stage/usr" -DCMAKE_CXX_FLAGS=-DFMT_HEADER_ONLY "$@"
    cmake --build "$name.build" -j4
    DESTDIR="$stage" cmake --install "$name.build"
    find "$stage/usr/lib/$multiarch/cmake" -name '*.cmake' -exec \
        sed -i "/INTERFACE_INCLUDE_DIRECTORIES /s|\"/usr/|\"$stage/usr/|" {} +
}
build xcb-imdkit-1.0.9
build fcitx5-5.1.25 -DENABLE_WAYLAND=OFF -DENABLE_TEST=OFF -DENABLE_TESTING_ADDONS=OFF
# The installed CMake files are used by the other components before the
# package has been installed under /usr.
sed -i "/^set(FCITX_INSTALL_CMAKECONFIG_DIR /s|\"/usr/|\"$stage/usr/|" \
    "$stage/usr/lib/$multiarch/cmake/Fcitx5Utils/Fcitx5UtilsConfig.cmake"
# Boost 1.74 provides find/end on multi_index_container.
sed -i 's/map.contains(partialFinalString.substr(0, i))/map.find(partialFinalString.substr(0, i)) != map.end()/' \
    libime-1.1.18/src/libime/pinyin/pinyindata.cpp
build libime-1.1.18 -DENABLE_TEST=OFF
find "$stage/usr/lib/$multiarch/cmake" -path '*/LibIME*/*Config.cmake' -exec \
    sed -i "/IMPORTED_LOCATION /s|\"/usr/bin/|\"$stage/usr/bin/|" {} +
build fcitx5-gtk-5.1.8 -DENABLE_GTK4_IM_MODULE=OFF -DENABLE_GIR=OFF
build fcitx5-qt-5.1.17 -DENABLE_QT6=OFF
# This package builds the offline Pinyin engine without Lua extensions.
sed -i '/^find_package(Fcitx5ModuleLuaAddonLoader)$/d' fcitx5-chinese-addons-5.1.16/CMakeLists.txt
build fcitx5-chinese-addons-5.1.16 -DENABLE_TEST=OFF -DENABLE_GUI=OFF -DENABLE_CLOUDPINYIN=OFF
# New Fcitx headers no longer include stringutils transitively.
while IFS= read -r source; do
    if ! grep -Fq '#include <fcitx-utils/stringutils.h>' "$source"; then
        sed -i '1i#include <fcitx-utils/stringutils.h>' "$source"
    fi
done < <(grep -rlF --include='*.cpp' 'stringutils::' fcitx5-configtool-5.0.16/src)
build fcitx5-configtool-5.0.16 -DENABLE_KCM=OFF
test -x "$stage/usr/bin/fcitx5-config-qt"

for component in fcitx5-5.1.25 xcb-imdkit-1.0.9 libime-1.1.18 fcitx5-gtk-5.1.8 fcitx5-qt-5.1.17 fcitx5-chinese-addons-5.1.16 fcitx5-configtool-5.0.16; do
    doc="$stage/usr/share/doc/fcitx5/$component"
    mkdir -p "$doc"
    find "$component" -maxdepth 1 \( -name 'COPYING*' -o -name 'LICENSE*' \) \
        -exec cp -a -t "$doc" {} +
done

bash "$sources/package-fcitx5.sh" "$stage" "$output"
