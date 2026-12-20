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

static bool allowStandby(bool allowed, const char *ready, const char *wakeupSources)
{
    if (!allowed || access(ready, F_OK) != 0)
        return allowed;
    FILE *sources = fopen(wakeupSources, "r");
    if (!sources)
        return true;
    const bool active = usbConnectingActive(sources);
    fclose(sources);
    return !active;
}
