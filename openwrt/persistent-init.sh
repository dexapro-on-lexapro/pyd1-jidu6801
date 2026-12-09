#!/bin/sh

# PYD1 prepares the overlay before OpenWrt's preinit runs.
export INITRAMFS=1
stage=/.pyd1-boot
payload="$stage/payload"
lower="$stage/lower"
root="$stage/root"
phase=setup

device_node() {
    local node="$1" kind="$2" device
    [ -e "$node" ] && return 0
    device="$(cat "$3")" || return 1
    mknod "$node" "$kind" "${device%:*}" "${device#*:}"
}

payload_mtd() {
    local entry label
    for entry in /sys/class/mtd/mtd[0-9]*; do
        [ -r "$entry/name" ] || continue
        read -r label < "$entry/name" || continue
        if [ "$label" = ubi2 ]; then
            printf '%s\n' "${entry##*/mtd}"
            return 0
        fi
    done
    return 1
}

attached_ubi() {
    local entry attached
    for entry in /sys/class/ubi/ubi[0-9]*; do
        [ -r "$entry/mtd_num" ] || continue
        read -r attached < "$entry/mtd_num" || continue
        if [ "$attached" = "$1" ]; then
            printf '%s\n' "${entry##*/}"
            return 0
        fi
    done
    return 1
}

prepare_root() {
    local mtd ubi entry loop system state
    mkdir -p "$payload" "$lower" "$root" /proc /sys /dev || return 1
    mount -t proc proc /proc || return 1
    mount -t sysfs sysfs /sys || return 1
    [ -e /dev/null ] || mknod /dev/null c 1 3 || return 1
    device_node /dev/ubi_ctrl c /sys/class/misc/ubi_ctrl/dev || return 1
    device_node /dev/loop-control c /sys/class/misc/loop-control/dev || return 1
    for entry in /sys/class/block/loop[0-9]*; do
        [ -r "$entry/dev" ] || continue
        loop="/dev/${entry##*/}"
        device_node "$loop" b "$entry/dev" || return 1
    done

    phase=payload
    mtd="$(payload_mtd)" || return 1
    if ! ubi="$(attached_ubi "$mtd")"; then
        ubiattach -m "$mtd" || return 1
        ubi="$(attached_ubi "$mtd")" || return 1
    fi
    mount -t ubifs "$ubi:pyd1-payload" "$payload" || return 1
    system="$payload/system-25.12.6"
    state="$system/state"
    [ -d "$state/upper" ] && [ -d "$state/work" ] || return 1

    phase=squashfs
    (cd "$system" && sha256sum -c /pyd1-rootfs.sha256) || return 1
    mount -t squashfs -o ro,loop "$system/root.squashfs" "$lower" || return 1

    phase=overlay
    mount -t overlay -o "lowerdir=$lower,upperdir=$state/upper,workdir=$state/work" \
        overlay "$root" || return 1
    [ -x "$root/sbin/init" ] || return 1
    mkdir -p "$root/rom" "$root/overlay" "$root/mnt/pyd1-payload" || return 1
    mount -o move "$lower" "$root/rom" || return 1
    mount -o bind "$state" "$root/overlay" || return 1
    mount -o move "$payload" "$root/mnt/pyd1-payload" || return 1
}

if prepare_root; then
    umount /sys
    umount /proc
    exec switch_root "$root" /sbin/init
fi

# Detach the entire staging tree, including mounts already moved under root.
for point in "$root" "$lower" "$payload" /sys /proc; do
    umount -l "$point" 2>/dev/null || true
done
printf 'PYD1 persistent boot failed at %s; running RAM recovery.\n' "$phase" > /pyd1-boot-status
cat /pyd1-boot-status
exec /pyd1-ram-init
