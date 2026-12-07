#!/bin/bash
set -euo pipefail

exec unshare --mount --propagation private bash -eu -c '
    program=$1
    shift
    root=$(realpath chroot)
    packages=chroot.installed_tmp_pkgs
    test ! -e "$packages"
    scratch=$(mktemp -d)
    overlay=false
    cleanup() {
        if "$overlay"; then
            umount -R "$root" || return
        fi
        for name in sys proc dev/pts dev; do
            if mountpoint -q "$scratch/mounts/$name"; then
                umount "$scratch/mounts/$name" || return
            fi
        done
        umount -R "$scratch/lower" || return
        rm -f "$packages"
        rm -rf "$scratch"
    }
    mkdir "$scratch/lower" "$scratch/upper" "$scratch/work" "$scratch/mounts"
    mount --bind "$root" "$scratch/lower"
    trap cleanup EXIT

    for name in dev dev/pts proc sys; do
        if mountpoint -q "$root/$name"; then
            mkdir -p "$scratch/mounts/$name"
            mount --bind "$root/$name" "$scratch/mounts/$name"
        fi
    done
    mount -t overlay overlay -o "lowerdir=$scratch/lower,upperdir=$scratch/upper,workdir=$scratch/work" "$root"
    overlay=true
    for name in dev dev/pts proc sys; do
        if mountpoint -q "$scratch/mounts/$name"; then
            mount --bind "$scratch/mounts/$name" "$root/$name"
            umount "$scratch/mounts/$name"
        fi
    done
    "$program" "$@"
' grub-overlay "$@"
