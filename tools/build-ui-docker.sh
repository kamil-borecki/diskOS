#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Build the diskOS UI with the pinned Docker toolchains and private stock inputs.
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
image=${DISKOS_UI_BUILDER_IMAGE:-diskos-ui-builder}
cache=${DISKOS_UI_BUILD_CACHE:-"$repo/ui/.build-cache"}
headers=${STOCK_AV_HEADERS:-"$repo/ui/vendor-src/ffmpeg/ffmpeg-4.2.2.tar.xz"}
sysroot=${STOCK_SYSROOT:-"$cache/fixtures/v257"}

fail()
{
    echo "build-ui-docker: $*" >&2
    exit 1
}

[ -r "$headers" ] || fail "FFmpeg header archive not readable: $headers
Set STOCK_AV_HEADERS to the verified ffmpeg-4.2.2.tar.xz."
[ -d "$sysroot" ] || fail "stock V2.57 sysroot not found: $sysroot
Set STOCK_SYSROOT to the extracted V2.57 root filesystem."

for path in \
    lib/ld-linux-mipsn8.so.1 \
    lib/libc.so.6 \
    usr/lib/libavformat.so.58 \
    usr/lib/libavcodec.so.58 \
    usr/lib/libavutil.so.56
do
    [ -e "$sysroot/$path" ] || fail "stock sysroot is missing $path"
done

mkdir -p "$cache"

docker build -t "$image" "$repo/ui"

docker run --rm \
    -u "$(id -u):$(id -g)" \
    -v "$repo/ui:/src" \
    -v "$repo/tools:/tools:ro" \
    -v "$cache:/scratch" \
    -v "$headers:/inputs/ffmpeg-4.2.2.tar.xz:ro" \
    -v "$sysroot:/inputs/stock-v257:ro" \
    -e STOCK_AV_HEADERS=/inputs/ffmpeg-4.2.2.tar.xz \
    -e STOCK_SYSROOT=/inputs/stock-v257 \
    "$image"
