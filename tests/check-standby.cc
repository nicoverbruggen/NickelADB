#include "../standby.h"
#include <assert.h>

static void writeFile(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    assert(file);
    assert(fputs(text, file) >= 0);
    assert(fclose(file) == 0);
}

int main()
{
    writeFile("controller", "configured\n");
    assert(!allowStandby(true, "ready", "sources", "controller", "cable"));
    assert(allowStandby(true, "missing", "sources", "controller", "cable"));
    writeFile("controller", "suspended\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("cable", "4\n");
    assert(!allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("cable", "2\n");
    assert(!allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("cable", "1\n");
    assert(!allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("cable", "0\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("controller", "configured\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("cable", "3\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("cable", "2x\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("cable", "2\n");
    writeFile("controller", "not attached\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    unlink("controller");
    unlink("cable");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    assert(!allowStandby(false, "ready", "sources", "controller", "cable"));
    writeFile("sources", "name\tactive_count event_count wakeup_count expire_count active_since total_time\n"
          "battery 13 14 1 0 0 172\n"
          "usb_connecting  \t2  2 0 0 19996 20095\n");
    assert(!allowStandby(true, "ready", "sources", "controller", "cable"));
    assert(allowStandby(true, "missing", "sources", "controller", "cable"));

    // Unplugging clears active_since but leaves the counts and total time.
    writeFile("sources", "name active_count active_since total_time\nusb_connecting 2 0 73809\nbattery 5 1 100\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    assert(!allowStandby(false, "ready", "sources", "controller", "cable"));

    writeFile("sources", "name active_since\nusb_connecting_other 5\nusb 6\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("sources", "name total_time\nusb_connecting 123\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("sources", "name active_since\nusb_connecting 12x\n");
    assert(allowStandby(true, "ready", "sources", "controller", "cable"));
    writeFile("sources", "name active_since\nusb_connecting 1\n");
    assert(!allowStandby(true, "ready", "sources", "controller", "cable"));
}
