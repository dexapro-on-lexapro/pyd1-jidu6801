#!/bin/sh
# The release bundle places this script beside SHA256SUMS, bin/, image/ and router/.
set -eu
umask 022
bundle="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
mode="${1:-install}"
stock=/etc/pyd1
lock=/tmp/pyd1-install.lock
mount_dir=

fail() { printf 'PYD1: %s\n' "$*" >&2; exit 1; }
hash() { sha256sum "$1" | awk '{print $1}'; }
present() { [ -e "$1" ] || [ -L "$1" ]; }

[ "$#" -le 1 ] || fail 'usage: sh install-stock.sh [--check]'
case "$mode" in install|--check) ;; *) fail 'usage: sh install-stock.sh [--check]' ;; esac
[ "$(id -u)" = 0 ] || fail 'run from a root shell on the router'
[ "$(uname -r)" = 5.4.225 ] || fail 'requires the stock JIDU6801 R3.0.1 kernel'
grep -qx "DISTRIB_RELEASE='GMOBJIO_JIDU6801_R3.0.1'" /rom/etc/openwrt_release ||
    fail 'requires stock GMOBJIO_JIDU6801_R3.0.1'
(cd "$bundle" && sha256sum -c SHA256SUMS) || fail 'bundle checksum failed'
sh "$bundle/router/manage.sh" preflight
. "$bundle/router/payload.sh"
payload_mtd >/dev/null || fail 'expected a single 90 MiB ubi2 partition'
for utility in ubiattach ubimkvol mount sync; do
    command -v "$utility" >/dev/null || fail "stock utility missing: $utility"
done
"$bundle/bin/pyd1-stage" verify --image "$bundle/image/Image" \
    --dtb "$bundle/image/handoff.dtb" --initrd "$bundle/image/part1.bin"
if [ "$mode" = --check ]; then
    printf '%s\n' 'Board and bundle match. Install will check free UBI capacity.'
    exit 0
fi

mkdir "$lock" || fail 'installer already running'
cleanup() {
    cd /
    if [ -n "$mount_dir" ]; then
        if is_mounted "$mount_dir"; then umount "$mount_dir"; fi
        rmdir "$mount_dir"
    fi
    rmdir "$lock"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

if present "$stock"; then
    [ -d "$stock" ] && [ ! -L "$stock" ] &&
        cmp -s "$bundle/SHA256SUMS" "$stock/install.sha256" ||
        fail 'existing /etc/pyd1 belongs to another installation'
fi
! present "$stock/autofire-enable" || fail 'this installation already has automatic handoff enabled'
for path in /etc/init.d/pyd1-autofire /etc/rc.d/S99pyd1-autofire; do
    if present "$path" && [ ! -f "$stock/install.sha256" ]; then
        fail "existing startup entry: $path"
    fi
done
wifi=/etc/modules.d/mt7915e
wifi_hash=fd8732c429e8cd1efb15abff89ba677d0fc953ad2ca175d86a0cc4c4848d5ca6
if present "$wifi"; then
    [ "$(hash "$wifi")" = "$wifi_hash" ] || fail 'unreviewed stock Wi-Fi autoload file'
elif ! [ -f "$stock/mt7915e.stock" ]; then
    fail 'stock Wi-Fi autoload file is missing'
fi

ubi="$(attach_payload)" || fail 'could not attach ubi2 as UBI'
volume_exists() {
    local entry
    for entry in /sys/class/ubi/"${ubi}"_*/name; do
        [ -r "$entry" ] && [ "$(cat "$entry")" = pyd1-payload ] && return 0
    done
    return 1
}
if ! volume_exists; then
    available="$(cat "/sys/class/ubi/$ubi/avail_eraseblocks")"
    [ "$available" -ge 520 ] ||
        fail 'ubi2 has insufficient free space; existing volumes were preserved'
    ubimkvol "/dev/$ubi" -N pyd1-payload -m || fail 'could not create the PYD1 volume'
fi
mount_dir="$(mktemp -d /tmp/pyd1-install.XXXXXX)"
mount -t ubifs "$ubi:pyd1-payload" "$mount_dir" || fail 'could not mount the PYD1 volume'
cd "$mount_dir"
if present .install-bundle; then
    cmp -s "$bundle/SHA256SUMS" .install-bundle ||
        fail 'another bundle already owns this volume'
else
    [ -z "$(ls -A)" ] || fail 'existing payload data requires review'
    cp "$bundle/SHA256SUMS" .install-bundle
    sync
fi
for marker in .install-attempted .install-confirmed; do
    ! present "$marker" || fail 'this volume already booted an installer payload'
done

system=system-25.12.6
upper="$system/state/upper"
mkdir -p "$upper/etc/init.d" "$upper/etc/rc.d" "$system/state/work"
cp "$bundle/image/Image" "$bundle/image/handoff.dtb" "$bundle/image/part1.bin" .
cp "$bundle/image/root.squashfs" "$system/"
sha256sum -c "$bundle/image/payload.sha256"
cp "$bundle/router/confirm-install.init" "$upper/etc/init.d/pyd1-confirm-install"
chmod 755 "$upper/etc/init.d/pyd1-confirm-install"
ln -sf ../init.d/pyd1-confirm-install "$upper/etc/rc.d/S99pyd1-confirm-install"
touch .install-pending
sync
cd /
umount "$mount_dir"
rmdir "$mount_dir"
mount_dir=

mkdir -p "$stock"
cp "$bundle/SHA256SUMS" "$stock/install.sha256"
sh "$bundle/router/manage.sh" prepare-access
sh "$bundle/router/manage.sh" wire-access
cp "$bundle/bin/pyd1-stage" "$bundle/bin/pyd1-trial" "$bundle/bin/pyd1_handoff.ko" "$stock/"
cp "$bundle/router/payload.sh" "$bundle/image/payload.sha256" "$stock/"
cp "$bundle/router/autofire.init" /etc/init.d/pyd1-autofire
chmod 755 "$stock/pyd1-stage" "$stock/pyd1-trial" /etc/init.d/pyd1-autofire
ln -sf ../init.d/pyd1-autofire /etc/rc.d/S99pyd1-autofire
if present "$wifi"; then mv "$wifi" "$stock/mt7915e.stock"; fi
[ ! -e "$wifi" ] || fail 'stock Wi-Fi autoload remains enabled'
sync
touch "$stock/autofire-enable"
sync
printf '%s\n' 'Installed OpenWrt 25.12.6. Rebooting to try it once. LuCI is at 192.168.1.1.'
ubus call system reboot
