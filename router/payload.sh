#!/bin/sh
# Resolve the dedicated payload partition independently of the kernel's MTD numbering.

payload_mtd() {
    local entry label found=
    for entry in /sys/class/mtd/mtd[0-9]*; do
        [ -r "$entry/name" ] || continue
        read -r label < "$entry/name" || continue
        [ "$label" = ubi2 ] || continue
        [ -z "$found" ] || return 1
        [ "$(cat "$entry/size")" = 94371840 ] || return 1
        found="${entry##*/mtd}"
    done
    [ -n "$found" ] || return 1
    printf '%s\n' "$found"
}

payload_ubi() {
    local entry number
    for entry in /sys/class/ubi/ubi[0-9]*; do
        [ -r "$entry/mtd_num" ] || continue
        read -r number < "$entry/mtd_num" || continue
        if [ "$number" = "$1" ]; then
            printf '%s\n' "${entry##*/}"
            return 0
        fi
    done
    return 1
}

attach_payload() {
    local mtd ubi
    mtd="$(payload_mtd)" || return 1
    if ! ubi="$(payload_ubi "$mtd")"; then
        ubiattach -m "$mtd" >&2 || return 1
        ubi="$(payload_ubi "$mtd")" || return 1
    fi
    printf '%s\n' "$ubi"
}

is_mounted() {
    awk -v target="$1" '$2 == target {found=1} END {exit !found}' /proc/mounts
}
