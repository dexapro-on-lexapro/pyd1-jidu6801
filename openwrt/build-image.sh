#!/bin/bash
set -euo pipefail

profile=jiorouter_ax6000-jidu6101
out=/out
mkdir /builder
tar --zstd -xf /imagebuilder.tar.zst -C /builder --strip-components=1
cd /builder

packages="$(paste -sd' ' /opt/pyd1/packages.txt)"
make image PROFILE="$profile" PACKAGES="$packages" FILES=/opt/pyd1/files BIN_DIR=/builder/output

image="/builder/output/openwrt-25.12.6-mediatek-filogic-$profile-squashfs-sysupgrade.bin"
tar -xOf "$image" "sysupgrade-$profile/kernel" > /builder/kernel.itb
tar -xOf "$image" "sysupgrade-$profile/root" > "$out/root.squashfs"
dumpimage -T flat_dt -p 0 -o /builder/kernel.lzma /builder/kernel.itb
xz --format=lzma --decompress --stdout /builder/kernel.lzma > "$out/Image"
dumpimage -T flat_dt -p 1 -o "$out/handoff.dtb" /builder/kernel.itb
test "$(fdtget -t s "$out/handoff.dtb" / compatible)" = "jiorouter,ax6000-jidu6101 mediatek,mt7986a"
fdtput -t x "$out/handoff.dtb" /chosen linux,initrd-start 0 0
fdtput -t x "$out/handoff.dtb" /chosen linux,initrd-end 0 0
chmod 644 "$out/handoff.dtb"

unsquashfs -processors 2 -d /builder/ramfs "$out/root.squashfs"
cd /builder/ramfs
cat > init <<'INIT'
#!/bin/sh
export INITRAMFS=1
# OpenWrt's service namespaces need a mountable root during a RAM boot.
set -e
set -- *
mkdir /new_root
mount -t tmpfs tmpfs /new_root
cp -a "$@" /new_root/
exec switch_root /new_root /sbin/init
INIT
chmod 755 init
touch -r etc/openwrt_release init
find . -print0 | LC_ALL=C sort -z | cpio --quiet --null --create --format=newc --reproducible > "$out/part1.bin"

cp /builder/output/"openwrt-25.12.6-mediatek-filogic-$profile.manifest" "$out/packages.manifest"
cp /opt/pyd1/packages.txt "$out/packages.requested"
cd "$out"
sha256sum Image handoff.dtb part1.bin root.squashfs packages.manifest packages.requested > SHA256SUMS
