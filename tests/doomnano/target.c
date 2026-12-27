/* Runs a built app image on a bare Cortex-M33 (QEMU mps2-an505), as a stand-in
 * for the calculator's loader. target.py builds and runs it.
 *
 * Differences from the host tests: this executes the real ARM code, relocated,
 * with a 4 KiB stack enforced by MSPLIM, and with unaligned accesses, division
 * by zero and out-of-bounds data accesses trapped. Time comes from the number
 * of instructions executed (-icount), at CPU_MHZ.
 *
 * Not modelled: caches, bus wait states, the OS, interrupts, the real API.
 */
#include "evo_api.h"

#define REG(a) (*(volatile u32 *)(a))
#define RAM       0x38000000u           /* the MPU leaves only these open */
#define FB        0x38080000u
#define STACK     0x38100000u
#define STACK_SIZE 4096u
/* Odd seeds roll the clock over 32 bits a few seconds into the game. */
#define TICK_BASE (SEED % 2 ? 0u - 5000u : 1000u)
#define RAM_SIZE  0x10000u
#define TEXT_LINK 0x08000000u
#define RAM_LINK  0x20000000u

extern const u32 app_file[];
extern u32 stack_top[];
int main(void);
static void fault(void);

__attribute__((section(".vectors"), used)) static void *const vectors[16] = {
    stack_top, (void *)main, (void *)fault, (void *)fault, (void *)fault, (void *)fault,
    (void *)fault, (void *)fault,
};

static int semihost(int op, const void *arg)
{
    register int r0 __asm__("r0") = op;
    register const void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}
static void put(const char *s) { semihost(4, s); }
static void num(const char *label, u32 v)
{
    char b[12]; int i = 11;
    b[i] = 0;
    do b[--i] = (char)('0' + v % 10); while (v /= 10);
    put(label); put(b + i);
}
static void hex(const char *label, u32 v)
{
    char b[9];
    for (int i = 0; i < 8; i++) b[i] = "0123456789abcdef"[v >> (28 - 4 * i) & 15];
    b[8] = 0; put(label); put(b);
}
static void finish(int code)
{
    const u32 arg[2] = { 0x20026, (u32)code };
    semihost(0x20, arg);
    for (;;) { }
}

/* ---- Clock: SysTick counts 50 instructions per tick under -icount ------- */

static unsigned long long insns, waited;        /* both in instructions */
static u32 last_tick;
static void sample(void)
{
    u32 now = REG(0xE000E018);
    insns += ((last_tick - now) & 0xFFFFFF) * 50ull;
    last_tick = now;
}
static u32 ticks(void)
{
    sample();
    return TICK_BASE + (u32)((insns + waited) / (CPU_MHZ * 1000ull));
}

/* ---- API ---------------------------------------------------------------- */

static u32 presents, worst, total, game_frames, since_wait, longest_run, stack_min = ~0u;
static unsigned long long frame_start;
static AppAPI table;
static u32 queued;                      /* key events waiting to be read */

static void stack_probe(void)
{
    /* The deepest word that is no longer the fill pattern. */
    u32 a = STACK;
    while (a < STACK + STACK_SIZE && REG(a) == 0xA5A5A5A5u) a += 4;
    if (a < stack_min) stack_min = a;
}
static void yielded(void) { since_wait = 0; }
static void delay_ms(u32 ms)
{
    waited += ms * (CPU_MHZ * 1000ull);
    yielded();
}
/* present_rows is left out of the table on purpose: the game must not use it. */
static void present(void)
{
    stack_probe();
    sample();
    u32 took = (u32)(insns - frame_start);
    frame_start = insns;
    presents++;
    if (++queued > 8) { put("key events are not being read\n"); finish(7); }
    if (presents > 20) {                        /* past the intro and its fade */
        if (took > worst) worst = took;
        total += took / 1000;
        game_frames++;
    }
    if (++since_wait > longest_run) longest_run = since_wait;
    if (since_wait > 2) { put("frames without a delay_ms call\n"); finish(6); }
}
/* A held key queues one event per frame. The game has to keep up. */
static u16 poll_key(void)
{
    if (!queued) return 0;
    queued--;
    return K_UP;
}
static u32 script_rand = SEED + 1;
static int key_down(u16 key)
{
    if (presents > FRAMES) return key == K_CLEAR;
    if (presents < 18) return key == K_2ND;
    if (SEED == 0) return key == K_UP;          /* walk forward from the spawn */
    u32 r = (presents / 9 + 1) * script_rand * 2654435761u;
    r ^= r >> 15;
    if (key == K_UP) return r % 8 != 0;
    if (key == K_DOWN) return r % 8 == 0;
    if (key == K_LEFT) return r / 8 % 5 == 0;
    if (key == K_RIGHT) return r / 8 % 5 == 1;
    return key == K_2ND && presents % 7 < 2;
}
static void missing(void) { put("unexpected API call\n"); finish(4); }

/* ---- Startup and faults -------------------------------------------------- */

__attribute__((used)) static void report_fault(u32 *frame)
{
    u32 pc = 0, lr = 0;
    /* After a stack overflow the frame may not have been written. */
    if ((u32)frame >= STACK && (u32)frame < STACK + STACK_SIZE) { pc = frame[6]; lr = frame[5]; }
    hex("FAULT cfsr=", REG(0xE000ED28));
    hex(" hfsr=", REG(0xE000ED2C));
    hex(" addr=", REG(0xE000ED34));
    hex(" text pc=", pc - (u32)(app_file + 16));
    hex(" lr=", lr - (u32)(app_file + 16));
    num(" after presents=", presents);
    put("\n");
    finish(5);
}
__attribute__((naked)) static void fault(void)
{
    __asm__("mrs r0, psp\n ldr r1, =stack_top\n mov r2, #0\n msr msplim, r2\n"
            "mov sp, r1\n b report_fault\n");
}

static void region(u32 n, u32 base, u32 size, u32 ap, u32 xn)
{
    REG(0xE000ED98) = n;
    REG(0xE000ED9C) = base | ap << 1 | xn;
    REG(0xE000EDA0) = ((base + size - 1) & ~31u) | 1;
}

__attribute__((naked)) static int call_app(u32 entry, AppAPI *api, u32 sp, u32 got)
{
    /* Run on PSP with a hard limit. */
    __asm__("push {r8, r9, r10, lr}\n mov r9, r3\n mov r3, r0\n mov r0, r1\n sub r1, r2, #4096\n"
            "msr psp, r2\n msr psplim, r1\n mov r2, #2\n msr control, r2\n isb\n"
            "blx r3\n mov r2, #0\n msr control, r2\n isb\n pop {r8, r9, r10, pc}\n");
}

int main(void)
{
    REG(0xE000ED24) |= 7u << 16;                /* separate fault handlers */
    REG(0xE000ED14) |= 1u << 3 | 1u << 4;       /* trap unaligned and x/0 */

    const u32 *h = app_file;                    /* validated by target.py */
    u32 text = h[2], data = h[3], bss = h[4], relocs = h[9];
    const u32 *src = h + 16 + text / 4;
    /* Poison everything first: the loader only promises data and BSS. */
    for (u32 i = 0; i < RAM_SIZE; i += 4) REG(RAM + i) = 0xDEADBEEFu;
    for (u32 i = 0; i < data; i += 4) REG(RAM + i) = *src++;
    for (u32 i = 0; i < bss; i += 4) REG(RAM + data + i) = 0;
    for (; relocs; relocs--, src++) {
        u32 v = REG(RAM + *src);
        REG(RAM + *src) = v >= RAM_LINK ? v - RAM_LINK + RAM : v - TEXT_LINK + (u32)(h + 16);
    }
    for (u32 i = 0; i < STACK_SIZE; i += 4) REG(STACK + i) = 0xA5A5A5A5u;

    void (**slots)(void) = (void *)&table;
    for (u32 i = 0; i < sizeof table / 4; i++) slots[i] = missing;
    table.fb = (volatile u16 *)FB;
    table.ticks = ticks; table.delay_ms = delay_ms; table.present = present;
    table.key_down = key_down; table.poll_key = poll_key;
    table.api_version = 6;

    /* Only these are accessible: loader code and the app's text, loader data,
     * the app's data and BSS, framebuffer, stack. Everything else faults. */
    region(0, 0x10000000, 0x200000, 3, 0);
    region(1, 0x38200000, 0x100000, 1, 1);
    region(2, RAM, (data + bss + 31) & ~31u, 1, 1);
    region(3, FB, 320 * 240 * 2, 1, 1);
    region(4, STACK, STACK_SIZE, 1, 1);
    REG(0xE000EDC0) = 0xFF;
    REG(0xE000ED94) = 1;
    __asm__ volatile("dsb\n isb");

    REG(0xE000E014) = 0xFFFFFF; REG(0xE000E018) = 0; REG(0xE000E010) = 5;
    last_tick = REG(0xE000E018);

    int result = call_app(((u32)(h + 16) + h[7]) | 1, &table, STACK + STACK_SIZE, RAM + h[8]);
    num("returned ", (u32)result);
    num(" presents=", presents);
    num(" game_ms=", ticks() - TICK_BASE);
    num(" mean_kinsn=", total / game_frames);
    num(" worst_kinsn=", worst / 1000);
    num(" stack=", STACK + STACK_SIZE - stack_min);
    num(" longest_run_without_wait=", longest_run);
    put("\n");
    finish(result);
    return 0;
}
