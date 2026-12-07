#!/bin/bash
set -euo pipefail

# Keep the Bookworm live-build compatibility changes private to this invocation.
exec unshare --mount --propagation private bash -eu -c '
    scripts=/usr/lib/live/build
    replacements=$(mktemp -d)
    mounted=()
    cleanup() {
        for name in "${mounted[@]}"; do
            umount "$scripts/$name"
        done
        rm -f "$replacements/chroot_dpkg" "$replacements/chroot_hostname" "$replacements/binary_grub-efi"
        rmdir "$replacements"
    }
    trap cleanup EXIT

    python3 - "$scripts" "$replacements" <<'"'"'PY'"'"'
import sys
from pathlib import Path

sources, replacements = map(Path, sys.argv[1:])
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

source = sources / "binary_grub-efi"
script = source.read_text()
cleanup = """		PRE_APT_OPTIONS="${APT_OPTIONS}"
		APT_OPTIONS="${APT_OPTIONS} --allow-remove-essential"
		Remove_packages
		APT_OPTIONS="${PRE_APT_OPTIONS}" """
# The cached bootstrap is a disposable outer chroot. Leave its signed
# bootloader packages installed until live-build discards that chroot.
cleanup = cleanup.rstrip()
if script.count(cleanup) != 1:
    raise SystemExit(f"Unrecognized Bookworm live-build script: {source}")
target = replacements / source.name
target.write_text(script.replace(
    cleanup,
    "\t\tif [ ! -e chroot/chroot.cache ]; then\n"
    + "\n".join("\t" + line for line in cleanup.splitlines())
    + "\n\t\tfi",
))
target.chmod(0o755)
PY

    for name in chroot_dpkg chroot_hostname binary_grub-efi; do
        mount --bind "$replacements/$name" "$scripts/$name"
        mounted+=("$name")
    done
    lb "$@"
' live-build "$@"
