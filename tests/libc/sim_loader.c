/* Bare-metal harness for QEMU mps2-an505 (Cortex-M33). It loads the image as
 * evoker/sdk/app_loader.c does and calls _start. Each launch checks the status,
 * SP and every callee-saved register. */
#include <stddef.h>
#include <stdint.h>
#include "../../api/evo_api.h"

#define SCRATCH 0x1F000u

/* evoker/tools/evimg.py: header, text, initial RAM, relocated RAM words. */
extern const uint32_t app_image[];
enum { TEXT = 2, DATA, BSS, HEAP_MIN, STACK, ENTRY, GOT, RELOCS, HEADER = 16 };

static int semihost(int op, const void *arg)
{
    register int r0 __asm__("r0") = op;
    register const void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}

static void out(const char *s) { semihost(4, s); }

static void out_num(int v)
{
    char b[12], *p = b + 11;
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    *p = 0;
    do *--p = (char)('0' + u % 10); while (u /= 10);
    if (v < 0) *--p = '-';
    out(p);
}

static void finish(int ok)
{
    uint32_t block[2] = { 0x20026, ok ? 0u : 1u };  /* ApplicationExit */
    semihost(0x20, block);
    for (;;) { }
}

void fault(void);
void fault(void) { out("FAULT\n"); finish(0); }

static uint16_t fb[320 * 240];
static char screen[24][41];
static unsigned char arena[SCRATCH + 0x2000] __attribute__((aligned(4096)));

static void f_clear(u16 c)
{
    for (int i = 0; i < 320 * 240; i++) fb[i] = c;
    for (int r = 0; r < 24; r++) for (int i = 0; i < 40; i++) screen[r][i] = ' ';
}
static void f_fill(int x, int y, int w, int h, u16 c)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) fb[(y + j) * 320 + x + i] = c;
}
static void f_text(int x, int y, const char *s, u16 c, int scale)
{
    (void)c; (void)scale;
    screen[y / 10][x / 8] = *s;
}
static void f_present(void) { }
static void f_rows(u32 a, u32 b) { (void)a; (void)b; }
static u16 f_key(void) { out("  wait_key\n"); return K_ENTER; }
static int f_save(int slot, const void *data, u32 len)
{
    char b[80];
    u32 i;
    (void)slot;
    for (i = 0; i < len && i < 79; i++) b[i] = ((const char *)data)[i];
    b[i] = 0;
    out("  "); out(b); out("\n");
    return 0;
}

static AppAPI api = {
    .fb = fb, .clear = f_clear, .fill_rect = f_fill, .draw_text = f_text,
    .wait_key = f_key, .present = f_present, .present_rows = f_rows,
    .save_write = f_save, .api_version = 5,
};

/* call_app(args[4], entry, skew, got): fills r4-r11 with known values, optionally
 * lowers SP by skew, and returns status in r0 and a mismatch mask in r1. */
uint64_t call_app(const uint32_t *args, uint32_t entry, uint32_t skew, uint32_t got);
__asm__(
    ".syntax unified\n.text\n.thumb_func\n.global call_app\ncall_app:\n"
    "  push {r4-r11, lr}\n  sub sp, #20\n"
    "  str r2, [sp, #8]\n"
    "  mov r12, r1\n  mov r9, r3\n  ldr r3, =sp_check\n  str r9, [r3, #8]\n"
    "  mov r4, sp\n  subs r4, r4, r2\n  str r4, [r3]\n  str r2, [r3, #4]\n"
    "  mov sp, r4\n"
    "  ldm r0, {r0-r3}\n"
    "  mov r4, #0x44\n  mov r5, #0x55\n  mov r6, #0x66\n  mov r7, #0x77\n"
    "  mov r8, #0x88\n  mov r10, #0xAA\n  mov r11, #0xBB\n"
    "  blx r12\n"
    "  movs r1, #0\n"
    "  cmp r4, #0x44\n  it ne\n  orrne r1, #1\n"
    "  cmp r5, #0x55\n  it ne\n  orrne r1, #2\n"
    "  cmp r6, #0x66\n  it ne\n  orrne r1, #4\n"
    "  cmp r7, #0x77\n  it ne\n  orrne r1, #8\n"
    "  cmp r8, #0x88\n  it ne\n  orrne r1, #16\n"
    "  ldr r3, =sp_check\n  ldr r3, [r3, #8]\n  cmp r9, r3\n  it ne\n  orrne r1, #32\n"
    "  cmp r10, #0xAA\n  it ne\n  orrne r1, #64\n"
    "  cmp r11, #0xBB\n  it ne\n  orrne r1, #128\n"
    "  ldr r3, =sp_check\n  ldr r2, [r3]\n  mov r4, sp\n"
    "  cmp r2, r4\n  it ne\n  orrne r1, #256\n"
    "  ldr r4, [r3, #4]\n  add r2, r4\n  mov sp, r2\n"
    "  add sp, #20\n  pop {r4-r11, pc}\n  .pool\n"
    ".bss\n.balign 4\nsp_check: .space 12\n.text\n");

static int launch(u32 mode, int want, uint32_t offset, uint32_t skew)
{
    unsigned char *base = arena + offset;
    uint32_t args[4];
    uint64_t r;
    int status, bad;

    for (size_t i = 0; i < sizeof arena; i++) arena[i] = 0xA5;
    const uint32_t *text = app_image + HEADER, *src = text + app_image[TEXT] / 4;
    uint32_t *ram = (uint32_t *)(void *)base;
    for (uint32_t i = 0; i < app_image[DATA] / 4; i++) ram[i] = *src++;
    for (uint32_t i = 0; i < app_image[BSS] / 4; i++) ram[app_image[DATA] / 4 + i] = 0;
    for (uint32_t i = 0; i < app_image[RELOCS]; i++) {
        uint32_t *word = ram + src[i] / 4;
        *word += *word >= 0x20000000u ? (uint32_t)base - 0x20000000u : (uint32_t)text - 0x08000000u;
    }

    args[0] = (uint32_t)&api;
    args[1] = (uint32_t)base;
    args[2] = (uint32_t)base + app_image[DATA] + app_image[BSS];
    args[3] = (uint32_t)base + SCRATCH;
    api.app_count = mode;
    f_clear(0);

    out("mode "); out_num((int)mode); out("\n");
    r = call_app(args, ((uint32_t)text + app_image[ENTRY]) | 1, skew, (uint32_t)base + app_image[GOT]);
    status = (int)(uint32_t)r;
    bad = (int)(r >> 32);
    for (int row = 0; row < 24; row++) {
        int n = 40;
        while (n && screen[row][n - 1] == ' ') n--;
        if (!n) continue;
        screen[row][n] = 0;
        out("  | "); out(screen[row]); out("\n");
        screen[row][n] = ' ';
    }
    out("  status "); out_num(status); out("\n");
    if (bad) { out("  REGISTERS CLOBBERED "); out_num(bad); out("\n"); }
    /* Nothing outside the scratch region may change. */
    for (size_t i = 0; i < sizeof arena; i++)
        if ((i < offset || i >= offset + SCRATCH) && arena[i] != 0xA5) {
            out("  WROTE OUTSIDE SCRATCH\n");
            bad = 1;
            break;
        }
    return !bad && status == want;
}

void harness(void);
void harness(void)
{
    static const int want[] = { 42, 7, 9, 134, 134, 134, 23, 134 };
    int ok = 1;
    for (u32 mode = 0; mode < 8; mode++)
        ok &= launch(mode, want[mode], mode & 1 ? 0x1000 : 0x40, 0);
    out(ok ? "TARGET PASS\n" : "TARGET FAIL\n");
    finish(ok);
}

extern uint32_t stack_top[];
__attribute__((section(".vectors"), used)) static const void *const vectors[16] = {
    stack_top, (const void *)harness, (const void *)fault, (const void *)fault,
    (const void *)fault, (const void *)fault, (const void *)fault, (const void *)fault,
};
