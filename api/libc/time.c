#include <time.h>
#include <stdint.h>
#include <evo_runtime.h>

clock_t clock(void)
{
    return (clock_t)evo_api()->ticks();
}

time_t time(time_t *result)
{
    static time_t value;
    static uint32_t last_tick;
    static int initialized;
    AppAPI *api = evo_api();

    if (!initialized) {
        u32 hour = 0, minute = 0;
        api->get_time(&hour, &minute);
        value = (time_t)hour * 3600UL + (time_t)minute * 60UL;
        last_tick = api->ticks();
        initialized = 1;
    } else {
        uint32_t now = api->ticks();
        uint32_t delta = now - last_tick;
        value += (time_t)(delta / 1000u);
        last_tick += (delta / 1000u) * 1000u;
    }
    if (result) *result = value;
    return value;
}

double difftime(time_t end, time_t start)
{
    return (double)(end - start);
}
