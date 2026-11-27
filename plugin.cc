#include "NickelHook.h"
#include <QCoreApplication>
#include <QProcess>
#include <QTimer>
#include <unistd.h>

#define MARKERS "/mnt/onboard/.adds/nickel-adb/"
#define SCRIPT "/usr/local/Kobo/wired-adb/wired-adb.sh"

static int initialize()
{
    if (access(MARKERS "enabled", F_OK) == 0 && QCoreApplication::instance()) {
        QTimer::singleShot(0, QCoreApplication::instance(), [] {
            QProcess::startDetached("/bin/sh", {SCRIPT, "start"}, "/");
        });
    }
    return 0;
}

static bool removePayload()
{
    return QProcess::execute("/bin/sh", {SCRIPT, "uninstall"}) == 0;
}

static nh_info info = {
    .name = "NickelADB",
    .desc = "Marker-controlled USB ADB",
    .uninstall_xflag = MARKERS "uninstall",
    .failsafe_delay = 5,
};
NickelHook(.init = initialize, .info = &info, .uninstall = removePayload)
