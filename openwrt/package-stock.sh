#!/bin/bash
set -euo pipefail

if [ "$#" -ne 3 ]; then
    printf 'Usage: bash openwrt/package-stock.sh PERSISTENT_BUNDLE STOCK_MODULE OUTPUT.tar.gz\n' >&2
    exit 2
fi
project="$(cd "$(dirname "$0")/.." && pwd)"
image="$(cd "$1" && pwd)"
module="$2"
output="$(cd "$(dirname "$3")" && pwd)/$(basename "$3")"
test ! -e "$output"
(cd "$image" && sha256sum -c SHA256SUMS)
printf '%s  %s\n' 69d0540f5c34524fa854df555a3fedb1c438d52b32deeedcbf4cc489d06cd247 "$module" | sha256sum -c -
root_digest="$(sha256sum "$image/root.squashfs" | awk '{print $1}')"
embedded="$(cpio --quiet -i --to-stdout pyd1-rootfs.sha256 ./pyd1-rootfs.sha256 < "$image/part1.bin")"
test "$embedded" = "$root_digest  root.squashfs"

scratch="$(mktemp -d)"
trap 'rm -r "$scratch"' EXIT
bundle="$scratch/pyd1-install"
mkdir -p "$bundle"/{bin,image,router}
cp "$project/router/install-stock.sh" "$bundle/"
for file in manage.sh access.init dropbear.init reset-guard.sh rc-local-fragment.sh \
    payload.sh autofire.init confirm-install.init; do
    cp "$project/router/$file" "$bundle/router/"
done
cp "$project/build/pyd1-stage" "$project/build/pyd1-trial" "$bundle/bin/"
cp "$module" "$bundle/bin/pyd1_handoff.ko"
cp "$image"/{Image,handoff.dtb,part1.bin,root.squashfs} "$bundle/image/"
(
    cd "$bundle/image"
    sha256sum Image handoff.dtb part1.bin
    printf '%s  system-25.12.6/root.squashfs\n' "$root_digest"
) > "$bundle/image/payload.sha256"
(
    cd "$bundle"
    find bin image router -type f -print | LC_ALL=C sort | xargs sha256sum
    sha256sum install-stock.sh
) > "$bundle/SHA256SUMS"
tar -czf "$output" -C "$scratch" pyd1-install
sha256sum "$output"
