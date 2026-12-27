/* Small functions of the CE's toolchain. They are weak, because programs often have
 * functions with such names. */
#include <evo_runtime.h>
#include <stdint.h>
#include <string.h>
#include <sys/rtc.h>
#include <sys/timers.h>
#include <sys/util.h>
#include <ti/getcsc.h>
#include <ti/getkey.h>
#include <ti/screen.h>
#include <time.h>
#include "internal.h"

#define WEAK __attribute__((weak))

static void wait_ms(u32 ms)
{
    if (__evo_show_screen) __evo_show_screen();
    evo_api()->delay_ms(ms);
}

WEAK void delay(uint16_t msec) { wait_ms(msec); }
WEAK void msleep(uint16_t msec) { wait_ms(msec); }
WEAK void ticksleep(unsigned long ticks) { wait_ms(ticks); }
WEAK void boot_WaitShort(void) { wait_ms(10); }

WEAK unsigned int sleep(unsigned int seconds)
{
    while (seconds--) wait_ms(1000);
    return 0;
}

WEAK int usleep(useconds_t usec)
{
    wait_ms(usec / 1000 + (usec % 1000 != 0));
    return 0;
}

/* xorshift32 */
static uint32_t random_state = 0x2545F491u;

WEAK void srandom(uint32_t seed) { random_state = seed ? seed : 0x2545F491u; }

WEAK uint32_t random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

uint32_t rtc_Time(void) { return (uint32_t)time(NULL) * 1000u + (uint32_t)clock(); }

void boot_GetTime(uint8_t *seconds, uint8_t *minutes, uint8_t *hours)
{
    time_t now = time(NULL);
    *seconds = (uint8_t)(now % 60);
    *minutes = (uint8_t)(now / 60 % 60);
    *hours = (uint8_t)(now / 3600 % 24);
}

uint8_t os_GetCSC(void)
{
    if (__evo_show_screen) __evo_show_screen();
    /* Programs wait for keys with an empty loop around this. */
    uint16_t key = evo_api()->poll_key();
    if (!key) evo_api()->delay_ms(1);
    return (uint8_t)__evo_ce_key(key);
}

uint16_t os_GetKey(void)
{
    static const uint8_t codes[57] = {
        [sk_Down] = k_Down, [sk_Left] = k_Left, [sk_Right] = k_Right, [sk_Up] = k_Up,
        [sk_Enter] = k_Enter, [sk_Clear] = k_Clear, [sk_Del] = k_Del, [sk_Mode] = k_Mode,
        [sk_Add] = k_Add, [sk_Sub] = k_Sub, [sk_Mul] = k_Mul, [sk_Div] = k_Div,
        [sk_Power] = k_Expon, [sk_LParen] = k_LParen, [sk_RParen] = k_RParen,
        [sk_Comma] = k_Comma, [sk_Chs] = k_Chs, [sk_DecPnt] = k_DecPnt,
        [sk_0] = k_0, [sk_1] = k_1, [sk_2] = k_2, [sk_3] = k_3, [sk_4] = k_4,
        [sk_5] = k_5, [sk_6] = k_6, [sk_7] = k_7, [sk_8] = k_8, [sk_9] = k_9,
        [sk_Graph] = k_Graph, [sk_Trace] = k_Trace, [sk_Zoom] = k_Zoom,
        [sk_Window] = k_Window, [sk_Yequ] = k_Yequ, [sk_Apps] = k_AppsMenu,
        [sk_Prgm] = k_Prgm, [sk_Stat] = k_Stat, [sk_Math] = k_Math, [sk_Vars] = k_Vars,
    };
    if (__evo_show_screen) __evo_show_screen();
    unsigned key = __evo_ce_key(evo_api()->wait_key());
    return key < sizeof codes && codes[key] ? codes[key] : 0xFF;
}

unsigned os_PutStrFull(const char *string)
{
    evo_console_write(string, strlen(string));
    return 1;
}

unsigned os_PutStrLine(const char *string) { return os_PutStrFull(string); }
