#ifndef EVO_TIME_H
#define EVO_TIME_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>

typedef unsigned long time_t;
typedef unsigned long clock_t;

/* Monotonic clock() is milliseconds, matching Evo's ticks(). */
#define CLOCKS_PER_SEC 1000UL

struct tm {
    int tm_sec, tm_min, tm_hour;
    int tm_mday, tm_mon, tm_year;       /* 1-31, 0-11, years since 1900 */
    int tm_wday, tm_yday, tm_isdst;     /* 0 is Sunday; days since January 1 */
};

clock_t clock(void);
/* Seconds since midnight. Only the calculator's time of day is known, not its date,
 * so the current date is always January 1, 1970. */
time_t time(time_t *result);
double difftime(time_t end, time_t start);

/* There are no time zones. The results are valid until the next call. */
struct tm *gmtime(const time_t *t);
struct tm *localtime(const time_t *t);
/* Also corrects fields that are out of range. */
time_t mktime(struct tm *tm);
char *asctime(const struct tm *tm);
char *ctime(const time_t *t);
/* All conversions of C99 except %E, %O, %G, %g, %V, %U, %W and %Z. */
size_t strftime(char *__restrict buf, size_t size, const char *__restrict format,
                const struct tm *__restrict tm);

#ifdef __cplusplus
}
#endif

#endif
