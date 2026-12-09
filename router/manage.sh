#!/bin/sh
# Run only on the explicitly identified JIDU6801. No automatic reboot.
set -eu
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BUNDLE=$(dirname "$DIR")
TARGET=/overlay/upper/sbin/procd
MERGED=/sbin/procd
STOCK=/rom/sbin/procd
EXPECTED_PROCD=cbd00d8102c236d3f2ee2c56c159a9133f574477ef89efc80d2be5f4daf0a3d1
EXPECTED_INIT=274772c31b3ff4916806df4bd6984a8039ed001168c84651cdceb33efa94fd02
EXPECTED_HEALTH=d762623226e8d612f130e4e98d3749c10a037e794d3da271f46e9853d3a30e85
EXPECTED_DROPBEAR=dd2433ab0aef6d994bae954928d5f2bcba10bef42c9f5bdaef3bddca1e15433e
# Reviewed immutable v0.1.0-probe predecessor; no other old binaries accepted.
PREDECESSOR=b527d59c261a6bc22ded8203ba2ee6b6b1e098bbcbca17591de5cf4dc5bb2876

fail() { printf 'PYD1: %s\n' "$*" >&2; exit 1; }
hash() { sha256sum "$1" | awk '{print $1}'; }
verify_bundle() { (cd "$BUNDLE" && sha256sum -c SHA256SUMS) || fail 'bundle verification failed'; }
recognized_launcher() {
    [ -f "$TARGET" ] && [ ! -L "$TARGET" ] || return 1
    LAUNCHER_HASH=$(hash "$TARGET")
    [ "$LAUNCHER_HASH" = "$(hash "$BUNDLE/bin/pyd1-probe")" ] || [ "$LAUNCHER_HASH" = "$PREDECESSOR" ]
}
identity() {
    [ "$(id -u)" = 0 ] || fail 'root is required'
    [ "$(uname -m)" = aarch64 ] || fail 'expected AArch64'
    grep -q 'GMOBJIO_JIDU6801_' /rom/etc/openwrt_release || fail 'stock release is not JIDU6801'
    [ -x "$STOCK" ] || fail 'original /rom/sbin/procd is unavailable'
    [ "$(hash "$STOCK")" = "$EXPECTED_PROCD" ] || fail 'unreviewed stock procd; collect this firmware first'
    [ "$(hash /rom/sbin/init)" = "$EXPECTED_INIT" ] || fail 'unreviewed stock init; collect this firmware first'
    [ "$(hash /proc/1/exe)" = "$EXPECTED_PROCD" ] || fail 'PID 1 is not the reviewed stock procd'
    awk '$2 == "/" && $3 ~ /^overlay/ && $4 ~ /(^|,)upperdir=\/overlay\/upper(,|$)/ {ok=1} END {exit !ok}' /proc/mounts || fail 'unexpected root overlay mapping'
    [ -d /overlay/upper ] || fail 'overlay upper directory unavailable'
}
status() {
    printf 'PID 1 executable: '; readlink /proc/1/exe
    if [ -e "$TARGET" ] || [ -L "$TARGET" ]; then
        printf 'Overlay procd SHA256: '; sha256sum "$TARGET"
    else
        printf 'No overlay procd launcher installed\n'
    fi
    if [ -r /tmp/pyd1-probe.json ]; then cat /tmp/pyd1-probe.json; fi
}
access_prerequisites() {
    [ "$(hash /rom/sbin/jDeviceHealthCheck)" = "$EXPECTED_HEALTH" ] || fail 'unreviewed ROM reset monitor'
    [ "$(uci -q get dropbear.@dropbear[0].Interface)" = lan ] || fail 'SSH must remain restricted to LAN'
    [ "$(uci -q get dropbear.@dropbear[0].Port)" = 22 ] || fail 'expected the existing SSH port 22'
    [ "$(hash /rom/etc/init.d/dropbear)" = "$EXPECTED_DROPBEAR" ] || fail 'unreviewed stock SSH startup script'
    [ "$(hash /etc/init.d/dropbear)" = "$EXPECTED_DROPBEAR" ] ||
        [ "$(hash /etc/init.d/dropbear)" = "$(hash "$BUNDLE/router/dropbear.init")" ] || fail 'unrecognized SSH startup modification'
    [ -z "$(uci -q changes dropbear)" ] || fail 'pending SSH config changes require review'
}
render_rc_local() {
    awk -v fragment="$BUNDLE/router/rc-local-fragment.sh" '
        /^exit 0$/ {
            while ((getline line < fragment) > 0) print line
            close(fragment)
            count++
        }
        {print}
        END {exit count != 1}
    ' /rom/etc/rc.local
}
case "${1:-status}" in
    status) status ;;
    preflight|preflight-install)
        verify_bundle
        identity
        if [ -e "$TARGET" ] || [ -L "$TARGET" ]; then
            { [ -L "$TARGET" ] && [ "$(readlink "$TARGET")" = "$STOCK" ]; } ||
                recognized_launcher || fail 'existing overlay procd needs individual review'
        fi
        [ "$(hash /sbin/procd)" = "$EXPECTED_PROCD" ] ||
            { recognized_launcher && [ "$(hash /sbin/procd)" = "$LAUNCHER_HASH" ]; } || fail 'unrecognized merged procd'
        if [ "$1" = preflight-install ]; then
            access_prerequisites
            expected_rc="$(render_rc_local)" || fail 'unexpected stock rc.local layout'
            [ "$(cat /etc/rc.local)" = "$expected_rc" ] ||
                [ "$(hash /etc/rc.local)" = "$(hash /rom/etc/rc.local)" ] ||
                fail 'custom rc.local must be reviewed before patching'
        fi
        printf 'Static deployment prerequisites match. Recovery, reset monitor and watchdog behavior still require live review.\n'
        ;;
    prepare-access)
        verify_bundle
        identity
        access_prerequisites
        # Neutralize the reviewed entry point in RAM before the first persistent
        # startup edit. Never overwrite its ELF or disable the hardware watchdog.
        GUARD="$BUNDLE/router/reset-guard.sh"
        if ! awk '$2 == "/sbin/jDeviceHealthCheck" {found=1} END {exit !found}' /proc/mounts; then
            [ "$(hash /sbin/jDeviceHealthCheck)" = "$EXPECTED_HEALTH" ] || fail 'unreviewed active reset monitor'
            if pidof jDeviceHealthCheck >/dev/null 2>&1; then fail 'reset checker is running; inspect it before proceeding'; fi
            mount -o bind "$GUARD" /sbin/jDeviceHealthCheck
        fi
        [ "$(hash /sbin/jDeviceHealthCheck)" = "$(hash "$GUARD")" ] || fail 'volatile reset guard did not take effect'
        if pidof jDeviceHealthCheck >/dev/null 2>&1; then fail 'reset checker raced guard setup'; fi
        /etc/init.d/jHealthCheck disable
        [ ! -e /etc/rc.d/S90jHealthCheck ] || fail 'reset service startup remains enabled'
        ACCESS=/etc/init.d/pyd1-access
        LINK=/etc/rc.d/S99pyd1-access
        if [ -e "$ACCESS" ] || [ -L "$ACCESS" ]; then
            [ ! -L "$ACCESS" ] || fail 'unrecognized access hook symlink'
            ACCESS_HASH=$(hash "$ACCESS")
            [ "$ACCESS_HASH" = "$(hash "$BUNDLE/router/access.init")" ] ||
                [ "$ACCESS_HASH" = d1dca1e39126f8e85bdd7b9e121fabd0fcfa6e3593142aab166367cddc78f495 ] ||
                [ "$ACCESS_HASH" = d4e2a5e293bb4180f6c0c039ba7cd09afbeac01fb574772f5835df93a4e67b62 ] ||
                [ "$ACCESS_HASH" = d53df79c95f66250927f8fe0817b611fbc33883b5a779a6f9841866382fa782e ] || fail 'unrecognized access hook'
        fi
        if [ -e "$LINK" ] || [ -L "$LINK" ]; then
            [ -L "$LINK" ] && [ "$(readlink "$LINK")" = ../init.d/pyd1-access ] || fail 'unrecognized access startup link'
        fi
        TEMP=$(mktemp /etc/init.d/.pyd1-access.XXXXXX)
        trap 'rm -f "$TEMP"' EXIT HUP INT TERM
        cp "$BUNDLE/router/access.init" "$TEMP"
        chmod 0755 "$TEMP"
        [ "$(hash "$TEMP")" = "$(hash "$BUNDLE/router/access.init")" ] || fail 'access hook verification failed'
        mv "$TEMP" "$ACCESS"
        ln -sf ../init.d/pyd1-access "$LINK"
        # Preserve stock service, auth, keys, LAN binding and reload triggers.
        TEMP=$(mktemp /etc/init.d/.pyd1-dropbear.XXXXXX)
        cp "$BUNDLE/router/dropbear.init" "$TEMP"
        chmod 0755 "$TEMP"
        [ "$(hash "$TEMP")" = "$(hash "$BUNDLE/router/dropbear.init")" ] || fail 'SSH startup patch verification failed'
        mv "$TEMP" /etc/init.d/dropbear
        if [ "$(uci -q get dropbear.@dropbear[0].enable)" != 1 ]; then
            uci -q set dropbear.@dropbear[0].enable=1
            uci -q commit dropbear
        fi
        [ "$(uci -q get dropbear.@dropbear[0].enable)" = 1 ] || fail 'SSH enabled setting did not persist'
        sync
        printf 'Reviewed reset service disabled; LAN SSH enabled persistently; stock SSH boot policy patched. Existing SSH sessions retained; no reboot performed.\n'
        ;;
    wire-access)
        verify_bundle
        identity
        [ ! -e /etc/rc.d/S90jHealthCheck ] || fail 'reset service startup is still enabled'
        if pidof jDeviceHealthCheck >/dev/null 2>&1; then fail 'reset checker is running'; fi
        [ "$(hash /etc/init.d/pyd1-access)" = "$(hash "$BUNDLE/router/access.init")" ] || fail 'unreviewed access hook'
        TEMP=$(mktemp /etc/.pyd1-rc-local.XXXXXX)
        trap 'rm -f "$TEMP"' EXIT HUP INT TERM
        render_rc_local > "$TEMP" || fail 'unexpected stock rc.local layout'
        if cmp -s "$TEMP" /etc/rc.local; then
            printf 'Stock rc.local already invokes the access hook\n'
            exit 0
        fi
        [ "$(hash /etc/rc.local)" = "$(hash /rom/etc/rc.local)" ] || fail 'custom rc.local must be reviewed before patching'
        chmod 0644 "$TEMP"
        mv "$TEMP" /etc/rc.local
        sync
        printf 'Access hook wired into existing stock rc.local; no reboot performed.\n'
        ;;
    install-probe)
        # First installation is deliberately gated on the reset monitor being
        # disabled. How to do that is a live-device investigation, not guessed here.
        verify_bundle
        identity
        [ "$(uci -q get dropbear.@dropbear[0].enable)" = 1 ] || fail 'persistent SSH is not enabled'
        [ "$(uci -q get dropbear.@dropbear[0].Interface)" = lan ] || fail 'expected LAN-only SSH'
        [ "$(hash /etc/init.d/dropbear)" = "$(hash "$BUNDLE/router/dropbear.init")" ] || fail 'reviewed SSH boot fix is not installed'
        ubus call service list '{"name":"dropbear"}' | jsonfilter -e '@.dropbear.instances.*.running' | grep -qx true || fail 'managed SSH service is not running'
        if [ -e "$TARGET" ] || [ -L "$TARGET" ]; then
            if [ -L "$TARGET" ]; then
                [ "$(readlink "$TARGET")" = "$STOCK" ] || fail 'unrecognized overlay procd symlink'
            else
                recognized_launcher || fail 'refusing to overwrite an existing overlay procd'
                [ "$(hash "$MERGED")" = "$LAUNCHER_HASH" ] || fail 'merged/upper launcher mismatch'
                if [ "$LAUNCHER_HASH" = "$(hash "$BUNDLE/bin/pyd1-probe")" ]; then
                    printf 'This exact probe is already installed; no changes made\n'
                    exit 0
                fi
            fi
        fi
        [ "$(hash /sbin/procd)" = "$EXPECTED_PROCD" ] ||
            { recognized_launcher && [ "$(hash /sbin/procd)" = "$LAUNCHER_HASH" ]; } || fail 'unrecognized merged procd'
        [ ! -e /etc/rc.d/S90jHealthCheck ] || fail 'jHealthCheck is enabled; investigate and disable its reset path before installation'
        if pidof jDeviceHealthCheck >/dev/null 2>&1; then fail 'jDeviceHealthCheck is running'; fi
        # Mutate through the merged mount, never its live backing upperdir.
        TEMP=$(mktemp /sbin/.pyd1.XXXXXX)
        trap 'rm -f "$TEMP"' EXIT HUP INT TERM
        cp "$BUNDLE/bin/pyd1-probe" "$TEMP"
        chmod 0755 "$TEMP"
        [ "$(hash "$TEMP")" = "$(hash "$BUNDLE/bin/pyd1-probe")" ] || fail 'temporary file verification failed'
        mv "$TEMP" "$MERGED"
        sync
        [ "$(hash /sbin/procd)" = "$(hash "$BUNDLE/bin/pyd1-probe")" ] || fail 'installed launcher is not visible through merged root'
        printf 'Probe installed in the writable overlay. No reboot performed.\n'
        ;;
    restore-stock)
        verify_bundle
        identity
        [ -f "$TARGET" ] && [ ! -L "$TARGET" ] || fail 'no regular overlay launcher to remove'
        recognized_launcher || fail 'refusing to remove an unrecognized file'
        [ "$(hash "$MERGED")" = "$LAUNCHER_HASH" ] || fail 'merged/upper launcher mismatch'
        # A symlink to ROM avoids both a whiteout and a stale copied stock binary.
        # Never modify a mounted overlay's backing upperdir directly.
        TEMP_DIR=$(mktemp -d /sbin/.pyd1-restore.XXXXXX)
        trap 'rm -f "$TEMP_DIR/procd"; rmdir "$TEMP_DIR" 2>/dev/null || true' EXIT HUP INT TERM
        ln -s "$STOCK" "$TEMP_DIR/procd"
        mv "$TEMP_DIR/procd" "$MERGED"
        sync
        [ -L "$MERGED" ] && [ "$(readlink "$MERGED")" = "$STOCK" ] || fail 'stock symlink restoration failed'
        [ "$(hash "$MERGED")" = "$EXPECTED_PROCD" ] || fail 'restored procd hash mismatch'
        printf 'Stock restored through a ROM symlink. No reboot performed.\n'
        ;;
    *) fail 'usage: manage.sh status|preflight|preflight-install|prepare-access|wire-access|install-probe|restore-stock' ;;
esac
