#!/bin/sh
# Run inside the Qt 5 compiler image from the temporary staging directory.
set -eu
cd /core/adbd
# No local transport, forwarding, network socket helpers, or Android services.
# Discard upstream host-only routines that share files with the device protocol.
# Undefined wrappers make any reachable call to a network socket API a link
# failure. Local socket pairs are used for communication between ADB threads.
/tc/qt5/bin/gcc -static -Wl,--wrap=socket,--wrap=bind,--wrap=listen,--wrap=connect,--wrap=accept,--wrap=accept4 -Os -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -DADB_HOST=0 -DHAVE_FORKEXEC=1 -D_GNU_SOURCE -DHAVE_SYMLINKS \
    -I. -I../include adb.c fdevent.c transport.c transport_usb.c sockets.c \
    services.c file_sync_service.c usb_linux_client.c utils.c -lpthread -o "$1"
