#include "flash_access.h"

/* Flash clients run sequentially in the foreground. */
static bool busy;
bool flash_access_init(void) { busy = false; return true; }
bool flash_access_take(void)
{
    if (busy)
        return false;
    busy = true;
    return true;
}
void flash_access_give(void) { busy = false; }
