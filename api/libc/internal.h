/* Private to api/libc; apps should include evo_runtime.h instead. */
#ifndef EVO_LIBC_INTERNAL_H
#define EVO_LIBC_INTERNAL_H

#include <stddef.h>
#include "../include/evo_runtime.h"

/* Filled in by _start. Layout is shared with crt0.S. */
struct evo_crt_state {
    AppAPI *api;
    unsigned char *base;
    unsigned char *heap_low;
    unsigned char *heap_high;
    void *saved_sp;
    char *argv_end;     /* always NULL; main() receives its address as argv */
};

extern struct evo_crt_state __evo_crt_state;

void __evo_run_init(void);

#ifdef __cplusplus
extern "C"
#endif
/* Show a message, wait for a key and end the program. */
void __evo_fatal(const char *message) __attribute__((noreturn));

/* Draw one character without presenting. */
void __evo_console_putc(char c);
/* A horizontal line in a GraphX color, clipped to the screen. */
/* What GraphX draws on now, 320 bytes per row. */
unsigned char *__evo_gfx_pixels(void);

extern const unsigned char __evo_font[95][8], __evo_font_widths[95];

void __evo_gfx_span(int x, int y, int width, unsigned char color);

/* The Evo has a toggle key where the CE has +, so + - * / sit one place further, and ^
 * is where the CE has x^-1. Programs for the CE get the codes of the CE's keys. */
static inline unsigned __evo_ce_key(unsigned key)
{
    if (key == K_TOGGLE) return 46;     /* sk_Recip */
    if (key == K_POW) return 14;        /* sk_Power */
    return key >= K_ADD && key <= K_DIV ? key - 1 : key;
}

/* Set by gfx_Begin(). Everything that waits or reads keys calls it. */
extern void (*__evo_show_screen)(void);

/* Set once a file is open for writing; exit() calls it. */
extern void (*__evo_store_files)(void);

/* End of one stdio call: present changed rows if auto-present is on. */
void __evo_console_end(void);

#endif
