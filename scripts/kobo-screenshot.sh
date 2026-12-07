#!/bin/sh
# Saves the reader's screen as a BMP file through ADB.
#
# Usage: scripts/kobo-screenshot.sh OUTPUT.bmp
#
# It copies the visible part of /dev/fb0 to /tmp on the reader, pulls it and
# removes it. A 32-bit framebuffer keeps its pixels in BMP's blue, green, red
# order, so the file is the framebuffer behind a BMP header. Other pixel
# depths are refused. When the framebuffer row has padding, the image is as
# wide as the row.
set -eu
here=$(dirname "$0")
. "$here/kobo-touch.sh"

if [ $# -ne 1 ]; then
    echo "Usage: $0 OUTPUT.bmp" >&2
    exit 2
fi
output=$1

read_sys() {
    kobo_adb shell cat "/sys/class/graphics/fb0/$1" </dev/null | tr -d '\r' | head -n 1
}
bits=$(read_sys bits_per_pixel)
stride=$(read_sys stride)
height=$(read_sys modes | sed -n 's/^[A-Z]*:[0-9]*x\([0-9]*\).*/\1/p')
pan_y=$(read_sys pan | sed -n 's/^[0-9]*,\([0-9]*\)$/\1/p')
if [ "$bits" != 32 ]; then
    echo "Only 32-bit framebuffers are supported; this one has $bits bits per pixel" >&2
    exit 1
fi
[ -n "$stride" ] && [ -n "$height" ] || { echo "Cannot read the framebuffer size" >&2; exit 1; }
width=$(( stride / 4 ))
pixels=$(( stride * height ))

remote=/tmp/kobo-screenshot.raw
kobo_adb shell "dd if=/dev/fb0 of=$remote bs=$stride skip=${pan_y:-0} count=$height 2>/dev/null; sync" </dev/null
raw="$output.raw"
trap 'rm -f "$raw"' EXIT
kobo_adb pull "$remote" "$raw" >/dev/null
kobo_adb shell "rm -f $remote" </dev/null
size=$(wc -c <"$raw" | tr -d ' ')
if [ "$size" -ne "$pixels" ]; then
    echo "Read $size bytes from the framebuffer, expected $pixels" >&2
    exit 1
fi

# BITMAPFILEHEADER and BITMAPINFOHEADER. A negative height stores the rows
# from the top, as the framebuffer does.
{
    printf 'BM'
    printf "$(kobo_le $(( 54 + pixels )) 4)"
    printf "$(kobo_le 0 4)"
    printf "$(kobo_le 54 4)"
    printf "$(kobo_le 40 4)"
    printf "$(kobo_le "$width" 4)"
    printf "$(kobo_le $(( 4294967296 - height )) 4)"
    printf "$(kobo_le 1 2)"
    printf "$(kobo_le 32 2)"
    printf "$(kobo_le 0 4)"
    printf "$(kobo_le "$pixels" 4)"
    printf "$(kobo_le 2835 4)"
    printf "$(kobo_le 2835 4)"
    printf "$(kobo_le 0 4)"
    printf "$(kobo_le 0 4)"
    cat "$raw"
} >"$output"
echo "$output: ${width}x${height}"
