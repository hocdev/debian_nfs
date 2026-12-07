#!/bin/bash
set -euo pipefail

# Keep the Bookworm live-build compatibility changes private to this invocation.
grub_helper=$(cd "$(dirname "$0")" && pwd)/build-grub-in-overlay.sh
exec unshare --mount --propagation private bash -eu -c '
    grub_helper=$1
    shift
    scripts=/usr/lib/live/build
    replacements=$(mktemp -d)
    mounted=()
    cleanup() {
        for name in "${mounted[@]}"; do
            umount "$scripts/$name"
        done
        rm -f "$replacements/chroot_dpkg" "$replacements/chroot_hostname" "$replacements/binary_grub-efi" "$replacements/isolated/binary_grub-efi"
        rmdir "$replacements/isolated"
        rmdir "$replacements"
    }
    trap cleanup EXIT

    mkdir "$replacements/isolated"
    python3 - "$scripts" "$replacements" "$grub_helper" <<'"'"'PY'"'"'
import shlex
import sys
from pathlib import Path

sources, replacements, grub_helper = map(Path, sys.argv[1:])
for name, path, replacement in (
    ("chroot_dpkg", "/sbin/start-stop-daemon", "ln -s /bin/true"),
    ("chroot_hostname", "/bin/hostname", None),
):
    source = sources / name
    script = source.read_text()
    add = f"Chroot chroot dpkg-divert --rename --quiet --add {path}"
    remove = f"rm -f chroot{path}\n\t\tChroot chroot dpkg-divert --rename --quiet --remove {path}"
    if script.count(add) != 1 or script.count(remove) != 1:
        raise SystemExit(f"Unrecognized Bookworm live-build script: {source}")

    # Register the diversion separately and atomically replace the executable.
    # The original executable remains in place until the substitute is ready.
    script = script.replace(add, f"""Chroot chroot dpkg-divert --no-rename --add {path}
		if [ ! -e chroot{path}.distrib ]; then
			cp -a chroot{path} chroot{path}.distrib
		fi""")
    script = script.replace(remove, f"""if [ -e chroot{path}.distrib ]; then
			mv -fT chroot{path}.distrib chroot{path}
		fi
		Chroot chroot dpkg-divert --no-rename --remove {path}""")
    if replacement:
        script = script.replace(
            f"ln -fs /bin/true chroot{path}",
            f"{replacement} chroot{path}.live-build\n"
            f"\t\tmv -fT chroot{path}.live-build chroot{path}",
        )
    else:
        script = script.replace(f"cat > chroot{path} ", f"cat > chroot{path}.live-build ")
        script = script.replace(
            f"chmod 755 chroot{path}",
            f"chmod 755 chroot{path}.live-build\n"
            f"\t\tmv -fT chroot{path}.live-build chroot{path}",
        )
    target = replacements / name
    target.write_text(script)
    target.chmod(0o755)

name = "binary_grub-efi"
script = (sources / name).read_text()
start = script.index("\t\t# Removing depends.")
end = script.index("\t\t;;", start)
if "\n\t\tRemove_packages\n" not in script[start:end]:
    raise SystemExit("Unexpected Bookworm live-build EFI cleanup")
target = replacements / "isolated" / name
target.write_text(script[:start] + script[end:])
target.chmod(0o755)
launcher = replacements / name
launcher.write_text(f"#!/bin/bash\nexec bash {shlex.quote(str(grub_helper))} {shlex.quote(str(target))} \"$@\"\n")
launcher.chmod(0o755)

PY

    for name in chroot_dpkg chroot_hostname binary_grub-efi; do
        mount --bind "$replacements/$name" "$scripts/$name"
        mounted+=("$name")
    done
    lb "$@"
' live-build "$grub_helper" "$@"
