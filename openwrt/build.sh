#!/bin/bash
set -euo pipefail

recipe="$(cd "$(dirname "$0")" && pwd)"
project="$(dirname "$recipe")"
version=25.12.6
name="openwrt-imagebuilder-$version-mediatek-filogic.Linux-x86_64.tar.zst"
checksum=8ce0da1e2fb3d0454ebeb1e3df5705f2145e09ffe6f00d5077c18369719daf83
work="$project/build/openwrt-$version"
archive="$work/$name"

mkdir -p "$work" "$project/dist"
if [ ! -f "$archive" ]; then
    release="https://downloads.openwrt.org/releases/$version/targets/mediatek/filogic"
    curl --fail --silent --show-error --location --retry 5 \
        --continue-at - --output "$archive.partial" "$release/$name"
    printf '%s  %s\n' "$checksum" "$archive.partial" | shasum -a 256 -c -
    mv "$archive.partial" "$archive"
fi
printf '%s  %s\n' "$checksum" "$archive" | shasum -a 256 -c -

builder="pyd1-jidu6801-openwrt-builder:$version"
docker build --platform linux/amd64 --tag "$builder" "$recipe"
output="$(mktemp -d "$project/dist/openwrt-$version.XXXXXX")"
chmod 755 "$output"
docker run --rm --platform linux/amd64 --cpus 4 \
    --mount "type=bind,source=$archive,target=/imagebuilder.tar.zst,readonly" \
    --mount "type=bind,source=$output,target=/out" \
    "$builder"
make -C "$project" build/pyd1-stage-host
"$project/build/pyd1-stage-host" verify \
    --image "$output/Image" --dtb "$output/handoff.dtb" --initrd "$output/part1.bin"
printf 'Build artifacts: %s\n' "$output"
