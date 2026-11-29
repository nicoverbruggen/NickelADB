#!/bin/sh
set -eu
fixture=$(mktemp -d)
export fixture
trap 'rm -rf "$fixture"' EXIT
g=$fixture/g1
config=$g/configs/c.1
strings=$g/strings/0x409
mkdir -p "$fixture/udc/controller" "$fixture/base" "$strings" "$config/strings/0x409" "$g/functions/mass_storage.0"
touch "$fixture/stock" "$g/UDC"
ln -s "$g/functions/mass_storage.0" "$config/mass_storage.0"
echo KOBOeReader > "$config/strings/0x409/configuration"
echo Kobo > "$strings/manufacturer"
echo 'eReader-4' > "$strings/product"
echo 0x2237 > "$g/idVendor"
echo 0x4162 > "$g/idProduct"
echo 'serial,model,4.46.23852' > "$fixture/version"

# Run the real startup and EXIT trap against an ejected stock gadget.
# Stop at FunctionFS, after checking the configuration that would be bound.
sed -e 's|^base=.*|base=$fixture/base|' -e 's|^stock=.*|stock=$fixture/stock|' \
    -e 's|^run=.*|run=$fixture/run|' -e 's|^g=.*|g=$fixture/kobo_wired_adb|' \
    -e 's|/sys/class/udc/|"$fixture"/udc/|g' -e 's|/mnt/onboard/.kobo/version|"$fixture/version"|g' \
    -e 's|/tmp/kobo-wired-adb.log|"$fixture/log"|g' \
    -e '/^mkdir -p \/dev\/usb-ffs/,$d' wired-adb.sh > "$fixture/helper"
cat >> "$fixture/helper" <<'END'
test -f "$run/borrowed"
test ! -e "$storage_link"
test -L "$g/configs/c.1/ffs.wiredadb"
test "$(cat "$g/idProduct")" = 0x4237
touch "$fixture/reached"
exit 1
END
run_session() {
    sh -c 'mount() { :; }; umount() { :; }; . "$fixture/helper"' sh session
}
if run_session; then exit 1; fi
test -f "$fixture/reached"
test ! -e "$fixture/kobo_wired_adb"
test ! -e "$fixture/run"
test ! -e "$g/functions/ffs.wiredadb"
test "$config/mass_storage.0" -ef "$g/functions/mass_storage.0"
test "$(cat "$g/idProduct")" = 0x4162
test "$(cat "$strings/product")" = eReader-4
rm "$fixture/reached"

# An active export or an unfamiliar function must remain untouched.
echo controller > "$g/UDC"
if run_session; then exit 1; fi
test ! -e "$fixture/reached"
test "$(cat "$g/UDC")" = controller
: > "$g/UDC"
mkdir "$g/functions/other"
if run_session; then exit 1; fi
test ! -e "$fixture/reached"
test "$config/mass_storage.0" -ef "$g/functions/mass_storage.0"
