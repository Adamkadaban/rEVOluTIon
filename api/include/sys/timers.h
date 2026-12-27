#ifndef EVO_SYS_TIMERS_H
#define EVO_SYS_TIMERS_H

/* The waiting functions of the CE's sys/timers.h. There are no timer registers;
 * use clock() to measure time. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int useconds_t;

void delay(uint16_t msec);
void msleep(uint16_t msec);
void ticksleep(unsigned long ticks);        /* of clock(), so milliseconds */
unsigned int sleep(unsigned int seconds);   /* returns 0 */
int usleep(useconds_t usec);                /* rounded up to milliseconds */
void boot_WaitShort(void);                  /* 10 ms */

#ifdef __cplusplus
}
#endif

#endif
