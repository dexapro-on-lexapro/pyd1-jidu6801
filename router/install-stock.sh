#!/bin/sh
# The release bundle places this script beside SHA256SUMS, bin/, image/ and router/.
set -eu
umask 022
mode="${1:-install}"
stock=/etc/pyd1
lock=/tmp/pyd1-install.lock
min_eraseblocks=520
mount_dir=

fail() { printf 'PYD1: %s\n' "$*" >&2; exit 1; }
hash() { sha256sum "$1" | awk '{print $1}'; }
present() { [ -e "$1" ] || [ -L "$1" ]; }

check_stock_abi() (
    # Reference: hardware-tested R3.0.1 and the handoff module pinned by package-stock.sh.
    [ "$(uname -m)" = aarch64 ] && [ "$(uname -r)" = 5.4.225 ] ||
        fail 'stock ABI requires Linux 5.4.225 on aarch64'

    stock_module=/lib/modules/5.4.225/leds-gpio.ko
    [ -r "$stock_module" ] || fail "stock ABI reference module is missing: $stock_module"
    strings "$stock_module" | grep -Fxq 'vermagic=5.4.225 SMP mod_unload aarch64' ||
        fail 'stock module vermagic differs from the handoff module'
    [ "$(hash "$stock_module")" = 5a56b417a62018145457c58bcd366c4042630fb9990dc585808f3e2934cc5c2a ] ||
        fail 'stock leds-gpio.ko differs from the validated ABI reference'

    config="$(zcat /proc/config.gz)" || fail 'could not read the running kernel configuration'
    # Bluetooth settings account for the known config differences on JIDU6701 R3.2.
    config_hash="$(printf '%s\n' "$config" |
        awk '/^CONFIG_[A-Z0-9_]+=|^# CONFIG_[A-Z0-9_]+ is not set$/ {
            if ($0 !~ /^(# )?CONFIG_BT([_=]| is not set)/) print
        }' | LC_ALL=C sort | sha256sum | awk '{print $1}')"
    [ "$config_hash" = aa874c9aed457ca6098d8323a6c3f5d2785208c1343ce21e3e2197295d4fcbaa ] ||
        fail "kernel config differs from the validated ABI reference outside Bluetooth (SHA-256 $config_hash)"

    # Check the handoff imports visible with CONFIG_KALLSYMS_ALL disabled.
    imports="__arch_copy_from_user __arch_copy_to_user __check_object_size __get_free_pages __stack_chk_fail \
_mcount free_pages kallsyms_lookup_name memcpy memset mutex_lock mutex_unlock noop_llseek printk \
proc_create remove_proc_entry seq_lseek seq_printf seq_read single_open single_release sscanf"
    missing="$(awk -v imports="$imports" '
        BEGIN {
            count = split(imports, required, " ")
            for (i = 1; i <= count; i++) pending[required[i]] = 1
        }
        NF == 3 { delete pending[$3] }
        END {
            for (i = 1; i <= count; i++)
                if (required[i] in pending) print required[i]
        }
    ' /proc/kallsyms)" || fail 'could not read the running kernel symbol table'
    [ -z "$missing" ] || fail "stock kernel symbols missing:
$missing"

    # The handoff uses SMC and flushes fixed ranges of the linear RAM mapping.
    [ "$(tr -d '\000' < /proc/device-tree/psci/method)" = smc ] ||
        fail 'stock firmware does not use the PSCI SMC conduit'
    ram="$(awk '/^[[:xdigit:]]+-[[:xdigit:]]+ : System RAM$/ {print $1}' /proc/iomem)"
    [ "$ram" = '40000000-42ffffff
43030000-4fbfffff
4ffc0000-5fffffff' ] || fail 'stock System RAM ranges differ from the validated handoff layout'

    printf '%s\n' 'Stock kernel ABI checks passed.'
)

volume_exists() {
    local entry
    for entry in /sys/class/ubi/"${ubi}"_*/name; do
        [ -r "$entry" ] && [ "$(cat "$entry")" = pyd1-payload ] && return 0
    done
    return 1
}

read_eraseblocks() (
    count="$(cat "$1")" || return 1
    case "$count" in ''|*[!0-9]*) return 1 ;; esac
    printf '%s\n' "$count"
)

legacy_volume() (
    set -- /sys/class/ubi/"${1}"_*/name
    [ "$#" -eq 1 ] && [ -r "$1" ] && [ "$(cat "$1")" = openwrt ] || return 1
    printf '%s\n' "${1%/name}"
)

check_ubi_space() (
    counter="/sys/class/ubi/$ubi/avail_eraseblocks"
    available="$(read_eraseblocks "$counter")" || fail 'could not read ubi2 free space'
    printf 'ubi2 (%s on mtd%s) has %s free eraseblocks (%s required).\n' \
        "$ubi" "$mtd" "$available" "$min_eraseblocks"
    [ "$available" -lt "$min_eraseblocks" ] || return 0

    legacy="$(legacy_volume "$ubi")" ||
        fail 'ubi2 has insufficient free space and no sole legacy openwrt volume to replace'
    reserved="$(read_eraseblocks "$legacy/reserved_ebs")" || fail 'could not read legacy volume size'
    [ "$((available + reserved))" -ge "$min_eraseblocks" ] ||
        fail 'ubi2 would still have insufficient free space after removing openwrt'
    if [ "$mode" = --check ]; then
        printf '%s\n' 'Installation will ask before deleting the legacy openwrt volume in ubi2.'
        return 0
    fi

    command -v ubirmvol >/dev/null || fail 'stock utility missing: ubirmvol'
    printf 'Delete the legacy openwrt volume on ubi2 (mtd%s) and permanently erase its contents? [y/N] ' \
        "$mtd" >&2
    IFS= read -r answer || fail 'no confirmation received. Existing volumes were preserved.'
    case "$answer" in
        [Yy]|[Yy][Ee][Ss]) ;;
        *) fail 'installation cancelled. Existing volumes were preserved.' ;;
    esac
    [ "$(payload_mtd)" = "$mtd" ] && [ "$(payload_ubi "$mtd")" = "$ubi" ] &&
        [ "$(legacy_volume "$ubi")" = "$legacy" ] &&
        [ "$(read_eraseblocks "$legacy/reserved_ebs")" = "$reserved" ] &&
        [ "$(read_eraseblocks "$counter")" = "$available" ] ||
        fail 'ubi2 changed during confirmation. Existing volumes were preserved.'
    ubirmvol "/dev/$ubi" -N openwrt || fail 'could not remove the legacy openwrt volume'
    available="$(read_eraseblocks "$counter")" || fail 'could not read ubi2 free space after removal'
    [ "$available" -ge "$min_eraseblocks" ] || fail 'ubi2 still has insufficient free space after removal'
)

[ "$#" -le 1 ] || fail 'usage: sh install-stock.sh [--check|--check-abi]'
case "$mode" in
    install|--check|--check-abi) ;;
    *) fail 'usage: sh install-stock.sh [--check|--check-abi]' ;;
esac
[ "$(id -u)" = 0 ] || fail 'run from a root shell on the router'
if [ "$mode" = --check-abi ]; then
    check_stock_abi
    exit 0
fi
release="$(sed -n "s/^DISTRIB_RELEASE='\(GMOBJIO_JIDU6801_R[0-9][0-9.]*\)'$/\1/p" /rom/etc/openwrt_release)" ||
    fail 'could not read stock JIDU6801 release'
case "$release" in
    GMOBJIO_JIDU6801_R3.0.1)
        [ "$(uname -r)" = 5.4.225 ] || fail 'R3.0.1 requires its stock Linux 5.4.225 kernel'
        printf '%s\n' 'Stock JIDU6801 R3.0.1 is the validated release.'
        ;;
    GMOBJIO_JIDU6801_R[0-9]*)
        printf 'Checking handoff compatibility for %s.\n' "$release"
        check_stock_abi || fail "$release did not pass the handoff compatibility checks"
        printf '%s passed the handoff compatibility checks. Continuing with install preflight.\n' "$release"
        ;;
    *) fail 'requires stock GMOBJIO_JIDU6801 firmware' ;;
esac
bundle="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
(cd "$bundle" && sha256sum -c SHA256SUMS) || fail 'bundle checksum failed'
sh "$bundle/router/manage.sh" preflight-install
. "$bundle/router/payload.sh"
mtd="$(payload_mtd)" || fail 'expected a single 90 MiB ubi2 partition'
for utility in ubiattach ubimkvol mount sync; do
    command -v "$utility" >/dev/null || fail "stock utility missing: $utility"
done
"$bundle/bin/pyd1-stage" verify --image "$bundle/image/Image" \
    --dtb "$bundle/image/handoff.dtb" --initrd "$bundle/image/part1.bin"
if [ "$mode" = --check ]; then
    if ! ubi="$(payload_ubi "$mtd")"; then
        printf '%s\n' 'ubi2 is unattached. Install mode will attach it and check free space.'
    elif volume_exists; then
        printf '%s\n' 'ubi2 already has a pyd1-payload volume. Install mode will check its contents.'
    else
        check_ubi_space
    fi
    printf '%s\n' 'Board and bundle preflight passed.'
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
if ! volume_exists; then
    check_ubi_space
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
