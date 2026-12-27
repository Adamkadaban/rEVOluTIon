#ifndef EVO_SYS_RTC_H
#define EVO_SYS_RTC_H

/* Only the time of day; see time.h. There are no clock registers or alarms. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Different at almost any time, for srand(). */
uint32_t rtc_Time(void);
void boot_GetTime(uint8_t *seconds, uint8_t *minutes, uint8_t *hours);

#ifdef __cplusplus
}
#endif

#endif
