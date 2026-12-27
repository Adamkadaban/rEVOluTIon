/* C half of the target test app. */
#include <assert.h>
#include <compression.h>
#include <math.h>
#include <errno.h>
#include <setjmp.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "evo_runtime.h"

void log_line(const char *s);
void leave_deep(int depth, int status);
int check_c(void);

extern unsigned char __bss_end[];

static const char *const names[] = { "zero", "one", "two" };    /* relocated */
static const char *const *names_ptr = names;
static uint32_t zeroed[64];

void log_line(const char *s)
{
    evo_api()->save_write(0, s, (u32)strlen(s));
}

__attribute__((constructor)) static void c_ctor(void) { log_line("c ctor"); }
__attribute__((destructor)) static void c_dtor(void) { log_line("c dtor"); }

__attribute__((noinline)) void leave_deep(int depth, int status)
{
    volatile char pad[24];
    pad[0] = (char)depth;
    void (*volatile leave)(int) = exit; /* hides noreturn from GCC's recursion check */
    if (!depth) { leave(status); return; }
    leave_deep(depth - 1, status);
    pad[1] = pad[0];
}

static jmp_buf jump;
__attribute__((noinline)) static void jump_out(int depth)
{
    volatile char pad[40];
    pad[0] = (char)depth;
    if (!depth) longjmp(jump, 5);
    jump_out(depth - 1);
    pad[1] = pad[0];
}

struct big { uint32_t w[40]; };
static struct big big_a, big_b;

int check_c(void)
{
    char buf[64];
    double aligned = 1.5;
    char *p;

#define NEED(e) do { if (!(e)) { log_line("BAD " #e); return 0; } } while (0)
    NEED(((uintptr_t)&aligned & 7) == 0);
    for (int i = 0; i < 64; i++) NEED(zeroed[i] == 0);
    zeroed[5] = 1;                      /* must be zero again next launch */
    NEED(!strcmp(names_ptr[2], "two"));
    NEED((unsigned char *)evo_heap_low() == __bss_end);
    NEED((unsigned char *)evo_heap_high() == (unsigned char *)evo_base() + 0x1F000);

    {
        volatile int visits = 0;
        int value = setjmp(jump);
        visits = visits + 1;
        if (!value) jump_out(6);
        NEED(value == 5 && visits == 2);
        if (visits == 2 && !setjmp(jump)) longjmp(jump, 0);
    }

    {
        volatile long double zero = 0, four = 4;
        NEED(coshl(zero) == 1 && powl(four, 0.5L) == 2 && fmal(four, four, 1) == 17 && sizeof zero == 8);
    }

    big_a.w[39] = 77;
    big_b = big_a;
    NEED(big_b.w[39] == 77);
    big_b = (struct big){ { 0 } };
    NEED(big_b.w[39] == 0);

    p = malloc(1000);
    NEED(p && !((uintptr_t)p & 7) && (unsigned char *)p >= __bss_end);
    free(p);
    p = malloc(evo_heap_largest_free());
    NEED(p);
    memset(p, 0xFF, 1000);
    NEED(!malloc(1) && errno == ENOMEM);
    free(p);

    NEED(strtol("-2147483649", NULL, 10) == LONG_MIN && errno == ERANGE);
    {
        volatile long long signed64 = -1234567890123LL;
        volatile unsigned int bits = 0xF0F0u;
        volatile float small = 1.25f;
        volatile double wide = small * 2.0;
        NEED(signed64 / 7 == -176366841446LL);
        NEED(__builtin_popcount(bits) == 8);
        NEED(wide == 2.5);
    }
    NEED(fabsf(sqrtf(16.0f) - 4.0f) < 1e-4f);
    NEED(fabsf(sinf(0.5f) - 0.4794255f) < 1e-3f);
    NEED(fabsf(atan2f(1.0f, 1.0f) - 0.785398f) < 1e-3f);
    NEED(fabsf(powf(2.0f, 10.0f) - 1024.0f) < 1e-2f);
    {
        static const uint8_t zx[] = { 0x41, 0x92, 0x00, 0x00, 0x00 };
        char out[16];
        size_t n = 0;
        NEED(evo_zx7_decompress((uint8_t *)out, sizeof out, zx, sizeof zx, &n) == 0);
        NEED(n == 6 && !memcmp(out, "AAAAAA", 6));
    }
    snprintf(buf, sizeof buf, "%d %lld %08x %.3f %s", -5, 1234567890123LL,
             0xBEEFu, aligned / 7, "ok");
    log_line(buf);
    return 1;
}
