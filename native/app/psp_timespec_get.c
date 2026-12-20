#include <time.h>

/* PSP newlib toolchains may declare C11 timespec_get without providing it.
 * Tilefinch only needs wall-clock seconds for this fallback path. */
int timespec_get(struct timespec *value, int base)
{
    if (value == NULL || base != TIME_UTC) return 0;
    time_t seconds = time(NULL);
    if (seconds == (time_t) -1) return 0;
    value->tv_sec = seconds;
    value->tv_nsec = 0;
    return base;
}
