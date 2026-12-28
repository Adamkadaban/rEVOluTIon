/* Runs a built EVXA (large) app on a bare Cortex-M33 (QEMU mps2-an505), as a
 * stand-in for the calculator. target.py builds and runs it.
 *
 * The app's text runs in place from read-only memory at an address it was not
 * linked for, and only the RAM block, display and archive files are
 * accessible. Unaligned and stray accesses fault. Time advances by one game
 * tic per frame, and the cost of a frame is the number of instructions
 * executed (-icount). Not modelled: flash latency, caches, the OS.
 */
#include "evo_api.h"

#define REG(a) (*(volatile u32 *)(a))
#define ARENA      0x38000000u
#define FB         0x38200000u
#define TEXT_LINK  0x08000000u
#define RAM_LINK   0x20000000u

extern const u32 app_file[], app_end[];
extern const struct { char name[8]; const void *data; u32 size; } files[];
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

static AppAPI table;
static u32 frames, worst, last_tick, clock_ms = 1000, stack_low, stack_size, text_base, digest;
static unsigned long long insns, frame_start, total, window;

static void sample(void)
{
    u32 now = REG(0xE000E018);
    insns += ((last_tick - now) & 0xFFFFFF) * 50ull;
    last_tick = now;
}

static void report(void)
{
    u32 a = stack_low;
    while (a < stack_low + stack_size && REG(a) == 0xA5A5A5A5u) a += 4;
    num("frames=", frames);
    num(" mean_kinsn=", (u32)(total / frames / 1000));
    num(" worst_kinsn=", worst / 1000);
    num(" stack=", stack_low + stack_size - a);
    num(" of ", stack_size);
    hex(" screens=", digest);
    put("\n");
}

static u32 ticks(void) { return clock_ms; }
static void delay_ms(u32 ms) { clock_ms += ms; }

/* Called at the start of each frame. Keys come from key_down only. */
static u16 poll_key(void)
{
    sample();
    u32 took = (u32)(insns - frame_start);
    frame_start = insns;
    clock_ms += 17;
    if (frames++ > 5) {
        total += took;
        window += took;
        if (took > worst) worst = took;
    }
    if (frames % 300 == 0) {
        num("frame ", frames); num(": ", window / 300 / 1000); put(" k instructions\n");
        window = 0;
    }
    if (frames % 50 == 0)
        for (u32 i = 0; i < 320 * 240 / 2; i++)
            digest = (digest ^ REG(FB + i * 4)) * 16777619u;
    if (frames == FRAMES) { report(); finish(0); }
    return 0;
}
/* Start the first game of the 2-in-1 cartridge, and go through its texts. */
static int key_down(u16 key)
{
    if (frames < 200) return 0;
    if (frames < 260) return key == K_2ND;
    return (key == (frames / 40 % 4 ? K_2ND : K_MODE)) && frames % 40 < 8;
}
static void get_time(u32 *h, u32 *m) { *h = 12; *m = 0; }
static u32 file_space(void) { return 1000000; }
static int file_write(const char *name, const void *data, u32 size)
{
    (void)data; put("write "); put(name); num(" ", size); put("\n"); return 0;
}
static int file_delete(const char *name) { (void)name; return 0; }
static const void *file_next(u32 *cursor, char *name, u32 *size)
{
    u32 i = (*cursor)++;
    if (!files[i].data) return 0;
    for (int k = 0; k < 8; k++) name[k] = files[i].name[k];
    name[8] = 0; *size = files[i].size;
    return files[i].data;
}
static void fill_rect(int x, int y, int w, int h, u16 color)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++)
        ((volatile u16 *)FB)[j * 320 + i] = color;
}
static u32 text_width(const char *s, int scale) { u32 n = 0; while (s[n]) n++; return n * 8 * scale; }
static void draw_text(int x, int y, const char *s, u16 c, int scale)
{
    (void)x; (void)y; (void)c; (void)scale; put("text: "); put(s); put("\n");
}

static const void *file_find(const char *name, u32 *size)
{
    for (u32 i = 0; files[i].data; i++) {
        u32 k = 0;
        while (k < 8 && files[i].name[k] == name[k] && name[k]) k++;
        if (k == 8 || files[i].name[k] == name[k]) {
            if (size) *size = files[i].size;
            return files[i].data;
        }
    }
    return 0;
}
static void clear(u16 color) { fill_rect(0, 0, 320, 240, color); }
/* Only the error screen draws text. */
static void draw_text_center(int x, int y, const char *s, u16 color, int scale)
{
    (void)x; (void)y; (void)color; (void)scale;
    put(s); put("\n");
}
static u16 wait_key(void) { finish(3); return 0; }
static void missing(void) { put("unexpected API call\n"); finish(4); }

__attribute__((used)) static void report_fault(u32 *frame)
{
    hex("FAULT cfsr=", REG(0xE000ED28));
    hex(" addr=", REG(0xE000ED34));
    hex(" text pc=", frame[6] - text_base + TEXT_LINK);
    hex(" lr=", frame[5] - text_base + TEXT_LINK);
    num(" frame=", frames);
    put("\n");
    finish(5);
}
__attribute__((naked)) static void fault(void)
{
    __asm__("mrs r0, psp\n b report_fault\n");
}

static void region(u32 n, u32 base, u32 size, u32 ap, u32 xn)
{
    REG(0xE000ED98) = n;
    REG(0xE000ED9C) = base | ap << 1 | xn;
    REG(0xE000EDA0) = ((base + size - 1) & ~31u) | 1;
}

/* r0 = entry, r1 = got, r2 = top of stack, r3 = arguments. */
__attribute__((naked)) static int call_app(u32 entry, u32 got, u32 sp, const u32 *args)
{
    __asm__("push {r4-r11, lr}\n mov r12, r0\n mov r9, r1\n msr psp, r2\n"
            "mov r0, #2\n mov r4, r3\n msr control, r0\n isb\n ldmia r4, {r0-r3}\n"
            "blx r12\n mov r2, #0\n msr control, r2\n isb\n pop {r4-r11, pc}\n");
}

int main(void)
{
    REG(0xE000ED24) |= 7u << 16;                /* separate fault handlers */
    REG(0xE000ED14) |= 1u << 4;                 /* trap division by zero */

    const u32 *h = app_file;                    /* validated by target.py */
    u32 text = h[2], data = h[3], bss = h[4], relocs = h[9];
    const u32 *src = h + 16;
    text_base = (u32)src;
    stack_size = h[6];
    stack_low = ARENA + ARENA_SIZE - stack_size;
    for (u32 i = 0; i < ARENA_SIZE; i += 4) REG(ARENA + i) = 0xDEADBEEFu;
    for (u32 i = 0; i < stack_size; i += 4) REG(stack_low + i) = 0xA5A5A5A5u;
    src += text / 4;
    for (u32 i = 0; i < data; i += 4) REG(ARENA + i) = *src++;
    for (u32 i = 0; i < bss; i += 4) REG(ARENA + data + i) = 0;
    for (; relocs; relocs--, src++) {
        u32 v = REG(ARENA + *src);
        REG(ARENA + *src) = v >= RAM_LINK ? v - RAM_LINK + ARENA : v - TEXT_LINK + text_base;
    }

    void (**slots)(void) = (void *)&table;
    for (u32 i = 0; i < sizeof table / 4; i++) slots[i] = missing;
    table.fb = (volatile u16 *)FB;
    table.ticks = ticks; table.delay_ms = delay_ms;
    table.key_down = key_down; table.poll_key = poll_key;
    table.file_find = file_find; table.clear = clear;
    table.get_time = get_time; table.file_space = file_space; table.file_write = file_write;
    table.file_delete = file_delete; table.file_next = (void *)file_next; table.fill_rect = fill_rect;
    table.text_width = text_width; table.draw_text = draw_text;
    table.draw_text_center = draw_text_center; table.wait_key = wait_key;
    table.api_version = 6;

    region(0, 0x10000000, 0x400000, 3, 0);      /* this program, app, files */
    region(1, 0x38300000, 0x10000, 1, 1);       /* this program's data */
    region(2, ARENA, ARENA_SIZE, 1, 1);
    region(3, FB, 320 * 240 * 2, 1, 1);
    REG(0xE000EDC0) = 0xFF;
    REG(0xE000ED94) = 1;
    __asm__ volatile("dsb\n isb");

    REG(0xE000E014) = 0xFFFFFF; REG(0xE000E018) = 0; REG(0xE000E010) = 5;
    last_tick = REG(0xE000E018);

    const u32 args[4] = { (u32)&table, ARENA, ARENA + data + bss, stack_low };
    int result = call_app((text_base + h[7]) | 1, ARENA + h[8], ARENA + ARENA_SIZE, args);
    num("app returned ", (u32)result);
    put("\n");
    finish(1);
    return 0;
}
