#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Run the add action against a mounted onboard volume and an ADB-only gadget.
sed -e 's|^run=.*|run=$fixture/run|' -e 's|^g=.*|g=$fixture/gadget|' \
    -e 's|^base=.*|base=$fixture|' -e 's|^stock=.*|stock=$fixture/stock|' \
    -e 's|/proc/mounts|"$fixture/mounts"|g' \
    -e 's|/proc/self/mountinfo|"$fixture/mountinfo"|g' \
    storage-handoff.sh > "$tmp/handoff.sh"
mkdir "$tmp/run" "$tmp/gadget"
echo 'controller /dev/mmcblk0p3 179:3' > "$tmp/run/composite"
echo controller > "$tmp/gadget/UDC"
echo '/dev/mmcblk0p3 /mnt/onboard vfat rw 0 0' > "$tmp/mounts"
echo '1 0 179:3 / /mnt/onboard rw - vfat /dev/mmcblk0p3 rw' > "$tmp/mountinfo"

status=0
fixture=$tmp ACTION=add PLATFORM=mt811 sh -c '
    flock() { :; }
    sync() { :; }
    umount() { echo umount >> "$fixture/calls"; return 1; }
    mktemp() {
        echo "mktemp $1" >> "$fixture/calls"
        return 1
    }
    . "$fixture/handoff.sh"
' || status=$?

test "$status" -eq 1
test "$(cat "$tmp/calls")" = "mktemp $tmp/run/storage-export.XXXXXX"
test "$(cat "$tmp/gadget/UDC")" = controller
