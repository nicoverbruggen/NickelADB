#include "../standby.h"
#include <assert.h>

static void table(const char *text)
{
    FILE *file = fopen("sources", "w");
    assert(file);
    assert(fputs(text, file) >= 0);
    assert(fclose(file) == 0);
}

int main()
{
    assert(allowStandby(true, "ready", "sources"));
    assert(!allowStandby(false, "ready", "sources"));
    table("name\tactive_count event_count wakeup_count expire_count active_since total_time\n"
          "battery 13 14 1 0 0 172\n"
          "usb_connecting  \t2  2 0 0 19996 20095\n");
    assert(!allowStandby(true, "ready", "sources"));
    assert(allowStandby(true, "missing", "sources"));

    // Unplugging clears active_since but leaves the counts and total time.
    table("name active_count active_since total_time\nusb_connecting 2 0 73809\nbattery 5 1 100\n");
    assert(allowStandby(true, "ready", "sources"));
    assert(!allowStandby(false, "ready", "sources"));

    table("name active_since\nusb_connecting_other 5\nusb 6\n");
    assert(allowStandby(true, "ready", "sources"));
    table("name total_time\nusb_connecting 123\n");
    assert(allowStandby(true, "ready", "sources"));
    table("name active_since\nusb_connecting 12x\n");
    assert(allowStandby(true, "ready", "sources"));
    table("name active_since\nusb_connecting 1\n");
    assert(!allowStandby(true, "ready", "sources"));
}
