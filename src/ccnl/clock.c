#include <sys/time.h>

#include <esp_timer.h>

int ccnl_esp32_gettimeofday(struct timeval *time, void *timezone)
{
    (void)timezone;
    const int64_t microseconds_per_second = 1000000;
    const int64_t elapsed = esp_timer_get_time();

    // current_time() uses zero seconds to mark an uninitialized origin.
    time->tv_sec = 1 + elapsed / microseconds_per_second;
    time->tv_usec = elapsed % microseconds_per_second;
    return 0;
}
