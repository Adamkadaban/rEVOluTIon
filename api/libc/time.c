#include <stdint.h>
#include <stdio.h>
#include <time.h>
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

/* Days since 1970 of a date; months count from 0 and can be out of range. */
static long days_of(long year, long month, long day)
{
    year += month / 12;
    month %= 12;
    if (month < 0) { month += 12; year--; }
    /* Years start in March, so that leap days are last. */
    month -= 2;
    if (month < 0) { month += 12; year--; }
    long era = (year >= 0 ? year : year - 399) / 400, y = year - era * 400;
    return era * 146097 + y * 365 + y / 4 - y / 100 + (153 * month + 2) / 5 + day - 1 - 719468;
}

struct tm *gmtime(const time_t *t)
{
    static struct tm tm;
    unsigned long seconds = *t % 86400;
    long days = (long)(*t / 86400), z = days + 719468;
    long era = z / 146097, d = z % 146097;
    long y = (d - d / 1460 + d / 36524 - d / 146096) / 365;
    long in_year = d - (365 * y + y / 4 - y / 100), month = (5 * in_year + 2) / 153;

    tm.tm_mday = (int)(in_year - (153 * month + 2) / 5 + 1);
    tm.tm_mon = (int)(month < 10 ? month + 2 : month - 10);
    tm.tm_year = (int)(era * 400 + y + (tm.tm_mon < 2) - 1900);
    tm.tm_hour = (int)(seconds / 3600);
    tm.tm_min = (int)(seconds / 60 % 60);
    tm.tm_sec = (int)(seconds % 60);
    tm.tm_wday = (int)((days + 4) % 7);
    tm.tm_yday = (int)(days - days_of(tm.tm_year + 1900L, 0, 1));
    tm.tm_isdst = 0;
    return &tm;
}

struct tm *localtime(const time_t *t) { return gmtime(t); }

time_t mktime(struct tm *tm)
{
    long long t = days_of(tm->tm_year + 1900L, tm->tm_mon, tm->tm_mday) * 86400LL +
                  tm->tm_hour * 3600LL + tm->tm_min * 60LL + tm->tm_sec;
    if (t < 0 || t > UINT32_MAX) return (time_t)-1;
    time_t result = (time_t)t;
    *tm = *gmtime(&result);
    return result;
}

size_t strftime(char *__restrict buf, size_t size, const char *__restrict format,
                const struct tm *__restrict tm)
{
    static const char days[] = "Sunday\0   Monday\0   Tuesday\0  Wednesday\0Thursday\0 Friday\0   Saturday";
    static const char months[] = "January\0  February\0 March\0    April\0    May\0      June\0     "
                                 "July\0     August\0   September\0October\0  November\0 December";
    size_t n = 0;
    int hour = tm->tm_hour % 12 ? tm->tm_hour % 12 : 12, year = tm->tm_year + 1900;

    for (; *format; format++) {
        char text[32] = { *format, 0 };
        const char *s = text, *nested = NULL;
        int value = 0, width = 2, pad = '0', limit = 31;
        if (*format == '%' && format[1]) {
            switch (*++format) {
            case 'a': limit = 3; /* fall through */
            case 'A': s = days + 10 * tm->tm_wday; width = 0; break;
            case 'b': case 'h': limit = 3; /* fall through */
            case 'B': s = months + 10 * tm->tm_mon; width = 0; break;
            case 'c': nested = "%a %b %e %H:%M:%S %Y"; break;
            case 'C': value = year / 100; break;
            case 'd': value = tm->tm_mday; break;
            case 'D': case 'x': nested = "%m/%d/%y"; break;
            case 'e': value = tm->tm_mday; pad = ' '; break;
            case 'F': nested = "%Y-%m-%d"; break;
            case 'H': value = tm->tm_hour; break;
            case 'I': value = hour; break;
            case 'j': value = tm->tm_yday + 1; width = 3; break;
            case 'm': value = tm->tm_mon + 1; break;
            case 'M': value = tm->tm_min; break;
            case 'n': text[0] = '\n'; width = 0; break;
            case 'p': s = tm->tm_hour < 12 ? "AM" : "PM"; width = 0; break;
            case 'r': nested = "%I:%M:%S %p"; break;
            case 'R': nested = "%H:%M"; break;
            case 'S': value = tm->tm_sec; break;
            case 't': text[0] = '\t'; width = 0; break;
            case 'T': case 'X': nested = "%H:%M:%S"; break;
            case 'u': value = tm->tm_wday ? tm->tm_wday : 7; width = 1; break;
            case 'w': value = tm->tm_wday; width = 1; break;
            case 'y': value = year % 100; break;
            case 'Y': value = year; width = 4; break;
            default: text[0] = *format; width = 0; break;
            }
            if (nested) {
                size_t length = strftime(buf + n, size - n, nested, tm);
                if (!length) return 0;
                n += length;
                continue;
            }
            if (width) snprintf(text, sizeof text, pad == ' ' ? "%*d" : "%0*d", width, value);
        }
        for (; *s && limit--; s++) {
            if (n + 1 >= size) return 0;
            buf[n++] = *s;
        }
    }
    if (n >= size) return 0;
    buf[n] = 0;
    return n;
}

char *asctime(const struct tm *tm)
{
    static char text[32];
    strftime(text, sizeof text, "%c\n", tm);
    return text;
}

char *ctime(const time_t *t) { return asctime(gmtime(t)); }
