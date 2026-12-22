#include "NickelHook.h"
#include "quick-settings.h"
#include "standby.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

#define MARKERS "/mnt/onboard/.adds/nickel-adb/"
#define PAYLOAD "/usr/local/Kobo/wired-adb"
#define SCRIPT PAYLOAD "/wired-adb.sh"

typedef void Device;
static Device *(*Device_getCurrentDevice)();
// Nickel's model name for the device ID in .kobo/version, such as "Kobo Clara BW".
static QString (*Device_getDeviceClassString)(const Device *);

static bool installFile(const char *name, bool executable)
{
    const QString path = QStringLiteral(PAYLOAD "/") + QString::fromLatin1(name);
    QFile resource(QStringLiteral(":/nickeladb/") + QString::fromLatin1(name));
    if (!resource.open(QIODevice::ReadOnly))
        return false;
    const QByteArray contents = resource.readAll();
    if (contents.isEmpty() || resource.error() != QFileDevice::NoError)
        return false;

    const QByteArray encoded = QFile::encodeName(path);
    struct stat info;
    if (lstat(encoded.constData(), &info) == 0) {
        if (!S_ISREG(info.st_mode))
            return false;
        QFile installed(path);
        const mode_t mode = executable ? 0755 : 0644;
        if ((info.st_mode & 07777) == mode && info.st_size == contents.size()
            && installed.open(QIODevice::ReadOnly) && installed.readAll() == contents
            && installed.error() == QFileDevice::NoError)
            return true;
    } else if (errno != ENOENT) {
        return false;
    }

    QSaveFile installed(path);
    auto permissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner
            | QFileDevice::ReadGroup | QFileDevice::ReadOther;
    if (executable)
        permissions |= QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther;
    return installed.open(QIODevice::WriteOnly) && installed.setPermissions(permissions)
            && installed.write(contents) == contents.size() && installed.commit();
}

static bool installPayload()
{
    // NickelHook can request removal before the generated resource initializer runs.
    if (!QFile::exists(QStringLiteral(":/nickeladb/adbd")))
        Q_INIT_RESOURCE(nickeladb_payload);
    const QString path = QStringLiteral(PAYLOAD);
    if (QFileInfo(path).isSymLink() || !QDir().mkpath(path)) {
        nh_log("Cannot create NickelADB payload directory");
        return false;
    }
    const struct {
        const char *name;
        bool executable;
    } files[] = {
        { "adbd", true }, { "LICENSE-adbd", false },
        { "wired-adb.sh", false }, { "storage-handoff.sh", true },
    };
    for (const auto &file : files) {
        if (!installFile(file.name, file.executable)) {
            nh_log("Cannot restore NickelADB payload file: %s", file.name);
            return false;
        }
    }
    return true;
}

static QString modelName()
{
    if (Device_getCurrentDevice && Device_getDeviceClassString) {
        if (const Device *device = Device_getCurrentDevice())
            return Device_getDeviceClassString(device);
    }
    return QString();
}

static int initialize()
{
    if (QCoreApplication::instance())
        QTimer::singleShot(0, QCoreApplication::instance(), [] { DebugSettings::install(installPayload, modelName); });
    if (access(MARKERS "enabled", F_OK) == 0 && QCoreApplication::instance()) {
        QTimer::singleShot(0, QCoreApplication::instance(), [] {
            if (installPayload()
                && !QProcess::startDetached("/bin/sh", {SCRIPT, "start", modelName()}, "/"))
                nh_log("Cannot start NickelADB helper");
        });
    }
    return 0;
}

static bool removePayload()
{
    const QFileInfo payload(QStringLiteral(PAYLOAD));
    if (!payload.exists() && !payload.isSymLink())
        return true;
    return installPayload() && QProcess::execute("/bin/sh", {SCRIPT, "uninstall"}) == 0;
}

static bool (*previousCanSuspend)(void *);

extern "C" bool nickelAdbCanSuspend(void *manager)
{
    return allowStandby(previousCanSuspend(manager), "/tmp/kobo-wired-adb/ready",
                        "/sys/kernel/debug/wakeup_sources",
                        "/tmp/kobo-wired-adb/controller-state", "/tmp/kobo-wired-adb/cable-state");
}

static nh_hook hooks[] = {
    {
        .sym = "_ZN12PowerManager10canSuspendEv",
        .sym_new = "nickelAdbCanSuspend",
        .lib = "libnickel.so.1.0.0",
        .out = nh_symoutptr(previousCanSuspend),
        .desc = "defer standby during a wired debugging connection or USB wakeup hold",
        .optional = true,
    },
    {},
};

static nh_info info = {
    .name = "NickelADB",
    .desc = "Marker-controlled USB ADB",
    .uninstall_xflag = MARKERS "uninstall",
    .failsafe_delay = 5,
};
static nh_dlsym dlsyms[] = {
    {
        .name = "_ZN6Device16getCurrentDeviceEv",
        .out = nh_symoutptr(Device_getCurrentDevice),
        .desc = "model name for ADB",
        .optional = true,
    },
    {
        .name = "_ZNK6Device20getDeviceClassStringEv",
        .out = nh_symoutptr(Device_getDeviceClassString),
        .desc = "model name for ADB",
        .optional = true,
    },
    {},
};
NickelHook(.init = initialize, .info = &info, .hook = hooks, .dlsym = dlsyms, .uninstall = removePayload)
