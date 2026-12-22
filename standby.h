#pragma once

#include <stdio.h>
#include <string.h>
#include <unistd.h>

// Nickel reads wakeup_count on the UI thread. That read can block for the
// entire USB session. Only active_since reports a current hold, as opposed
// to the cumulative event counts and times in the same debugfs table.
static bool usbConnectingActive(FILE *sources)
{
    char line[1024];
    const char *spaces = " \t\r\n";
    char *rest = nullptr;
    if (!fgets(line, sizeof(line), sources) || !strchr(line, '\n'))
        return false;
    const char *field = strtok_r(line, spaces, &rest);
    if (!field || strcmp(field, "name"))
        return false;
    int column = 0;
    while ((field = strtok_r(nullptr, spaces, &rest))) {
        ++column;
        if (!strcmp(field, "active_since"))
            break;
    }
    if (!field)
        return false;

    while (fgets(line, sizeof(line), sources)) {
        if (!strchr(line, '\n'))
            return false;
        field = strtok_r(line, spaces, &rest);
        if (!field || strcmp(field, "usb_connecting"))
            continue;
        for (int i = 0; i < column && field; ++i)
            field = strtok_r(nullptr, spaces, &rest);
        if (!field || field[strspn(field, "0123456789")])
            return false;
        return strpbrk(field, "123456789") != nullptr;
    }
    return false;
}

static bool readUsbState(const char *path, char (&value)[32])
{
    FILE *file = fopen(path, "r");
    if (!file)
        return false;
    bool ok = fgets(value, sizeof(value), file) && (strchr(value, '\n') || feof(file));
    fclose(file);
    if (ok)
        value[strcspn(value, "\r\n")] = '\0';
    return ok;
}

// USB bus suspend does not mean the host unplugged. A stale suspended
// controller alone must never keep the reader awake on battery.
static bool wiredHostConnected(const char *controller, const char *cable)
{
    char state[32], online[32];
    if (!readUsbState(controller, state))
        return false;
    const bool configured = !strcmp(state, "configured");
    if (!configured && strcmp(state, "suspended"))
        return false;
    if (!readUsbState(cable, online))
        return configured;
    // Some PMICs report the port class instead of a Boolean.
    return !strcmp(online, "1") || !strcmp(online, "2") || !strcmp(online, "4");
}

static bool allowStandby(bool allowed, const char *ready, const char *wakeupSources,
                         const char *controller, const char *cable)
{
    if (!allowed || access(ready, F_OK) != 0)
        return allowed;
    if (wiredHostConnected(controller, cable))
        return false;
    FILE *sources = fopen(wakeupSources, "r");
    if (!sources)
        return true;
    const bool active = usbConnectingActive(sources);
    fclose(sources);
    return !active;
}
