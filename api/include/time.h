#ifndef EVO_TIME_H
#define EVO_TIME_H

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long time_t;
typedef unsigned long clock_t;

/* Monotonic clock() is milliseconds, matching Evo's ticks(). */
#define CLOCKS_PER_SEC 1000UL

clock_t clock(void);
time_t time(time_t *result);
double difftime(time_t end, time_t start);

#ifdef __cplusplus
}
#endif

#endif
