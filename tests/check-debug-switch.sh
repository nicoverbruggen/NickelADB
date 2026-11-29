#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/markers"
touch "$tmp/version" "$tmp/markers/uninstall"
sed -e 's|^run=.*|run=$fixture/run|' -e 's|^markers=.*|markers=$fixture/markers|' \
    -e 's|^g=.*|g=$fixture/gadget|' -e 's|/mnt/onboard/.kobo/version|"$fixture/version"|g' \
    -e 's|/usr/bin/setsid|false|' wired-adb.sh > "$tmp/helper"
fixture=$tmp
export fixture
if sh "$tmp/helper" enable; then exit 1; fi
test ! -e "$tmp/markers/enabled"

touch "$tmp/markers/enabled"
mkdir "$tmp/run"
if sh "$tmp/helper" disable; then exit 1; fi
test -f "$tmp/markers/enabled"
test ! -e "$tmp/run/composite-stopping"

touch "$tmp/run/ready" "$tmp/run/composite"
mkdir -p "$tmp/gadget/configs/c.1/mass_storage.0"
if sh "$tmp/helper" disable; then exit 1; fi
test -f "$tmp/markers/enabled"
test ! -e "$tmp/run/composite-stopping"

# A probed layout does not authorize export or recovery before UDC bind.
mv "$tmp/run/composite" "$tmp/run/composite-pending"
sed -e 's|^run=.*|run=$fixture/run|' -e 's|^base=.*|base=$fixture|' \
    -e 's|^g=.*|g=$fixture/gadget|' storage-handoff.sh > "$tmp/handoff"
if sh "$tmp/handoff" cleanup-composite; then exit 1; fi
if ACTION=add sh "$tmp/handoff"; then exit 1; fi
test ! -e "$tmp/run/composite-stopping"
