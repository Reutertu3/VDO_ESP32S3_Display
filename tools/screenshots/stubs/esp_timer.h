/* PC stub for the screenshot tool. A fixed time (uptime 1:02:03) makes the screenshots repeatable. */
#pragma once
#include <stdint.h>
static inline int64_t esp_timer_get_time(void)
{
    return 3723000000LL;
}
