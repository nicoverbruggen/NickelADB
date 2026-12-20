#!/bin/sh
set -eu
cd "$(dirname "$0")"
test -f NickelHook/NickelHook.mk || { echo "Run git submodule update --init NickelHook" >&2; exit 1; }
mkdir -p build
image='ghcr.io/nicoverbruggen/kobuild:qt5-v0.5.3@sha256:cfb68715d110d02e91df589f1e8940e9781a91d88b2aaee536f5f3830876fb25'
mkdir -p build/android-tools
while read -r hash file; do
    dest=build/android-tools/$file
    if [ ! -f "$dest" ]; then
        tmp=$(mktemp "$dest.XXXXXX")
        trap 'rm -f "$tmp"' EXIT
        curl -fsSL "https://sources.buildroot.net/android-tools/$file" -o "$tmp"
        printf '%s  %s\n' "$hash" "$tmp" | shasum -a 256 -c -
        mv "$tmp" "$dest"
        trap - EXIT
    fi
    printf '%s  %s\n' "$hash" "$dest" | shasum -a 256 -c -
done < adbd-sources.sha256
sources=$(mktemp -d "$PWD/build/adbd-source.XXXXXX")
trap 'rm -rf "$sources"' EXIT
tar -xf build/android-tools/android-tools_4.2.2+git20130218.orig.tar.xz -C "$sources"
tar -xf build/android-tools/android-tools_4.2.2+git20130218-3ubuntu41.debian.tar.gz -C "$sources"
(cd "$sources/android-tools" && patch -s -p1 < ../debian/patches/add_adbd.patch)
mod_dir=$PWD
(cd "$sources/android-tools/core" && patch -s -p1 < "$mod_dir/usb-transport.patch" && cp adb/services.c adbd/services.c)
docker run --rm -v "$sources/android-tools/core:/core:ro" --pull missing --network none -v "$PWD:/src:ro" -v "$PWD/build:/out" --entrypoint sh "$image" -ec '
stage=$(mktemp -d)
trap '\''rm -rf "$stage"'\'' EXIT
app=$stage/plugin/payload
plugins=$stage/usr/local/Kobo/imageformats
mkdir -p "$app" "$plugins" "$stage/mnt/onboard/.adds/nickel-adb" "$stage/plugin"
touch "$stage/mnt/onboard/.adds/nickel-adb/uninstall"
cd "$stage/plugin"
cp /src/plugin.cc /src/standby.h /src/quick-settings.cc /src/quick-settings.h /src/Makefile /src/payload.qrc /src/adb-icon.png /src/usb-icon.svg .
mkdir NickelHook
cp /src/NickelHook/*.c /src/NickelHook/*.h /src/NickelHook/NickelHook.mk NickelHook/
sh /src/build-adbd.sh "$app/adbd"
cp /usr/share/common-licenses/Apache-2.0 "$app/LICENSE-adbd"
arm-linux-gnueabihf-strip "$app/adbd"
cp /src/wired-adb.sh /src/storage-handoff.sh "$app/"
export PKG_CONFIG_LIBDIR=/tc/qt5/sysroot/usr/lib/pkgconfig
make CROSS_COMPILE=/tc/qt5/bin/ PKG_CONFIG=pkg-config MOC=/tc/qt5/sysroot/usr/bin/moc RCC="/tc/qt5/sysroot/usr/bin/rcc -name nickeladb_payload" VERSION=v0.3 all
arm-linux-gnueabihf-strip -o "$plugins/libnickeladb.so" libnickeladb.so
cp "$app/adbd" /out/adbd
cd "$stage"
tar --owner=0 --group=0 -czf /out/KoboRoot.tmp ./usr/local/Kobo/imageformats/libnickeladb.so ./mnt/onboard/.adds/nickel-adb/uninstall
mv /out/KoboRoot.tmp /out/KoboRoot.tgz'
