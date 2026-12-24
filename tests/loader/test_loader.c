/* On-target tests for evoker/sdk/dynamic.S (QEMU mps2-an505, Cortex-M33). */
#include <stdint.h>
#include <string.h>
typedef uint32_t u32; typedef uint8_t u8;

extern u8 start[], app_image[], app_image_end[], raw_app[], raw_app_end[];
extern u8 app_fix_a[], app_fix_b[], app_fix_c[];
extern void dynamic_scan(void), dynamic_run_slot(void), run_ev2i(void);
extern u32 guarded_call(void (*fn)(void), u32 a, u32 b);
extern u8 stub_scratch[];
extern u32 stub_alloc_count;

#define SCR 0x1F000u
#define BASE_OFF 0x3000u
#define TOTAL (BASE_OFF + SCR)
#define SCRATCH (start + BASE_OFF)
#define W(off) (*(volatile u32 *)(start + (off)))
#define FAIL_REGS 0xBADC0DE5u

static struct { u32 a[4], sp, r9, data, self, bss, bss_or, cb; } probe;
static u8 pkg[0x20100] __attribute__((aligned(8)));
static u8 desc_info[48];
static u8 *slot_pkg[16];
static u32 slot_len[16], fails, checks, nested, shift;

static int semi(int op, const void *arg) {
    register int r0 __asm__("r0") = op; register const void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory", "cc"); return r0;
}
static void quit(int bad) { u32 a[2] = {0x20026, (u32)bad}; semi(0x20, a); for (;;) ; }
static void check(int ok, const char *name) {
    checks++;
    if (!ok) { fails++; semi(4, "FAIL "); semi(4, name); semi(4, "\n"); }
}

/* Firmware stubs. The info block mirrors +0x14 total, +0x1C inner, +0x24 base. */
u32 stub_lookup(u32 cls, const uint16_t *key, u32 n) {
    if (cls != 0x11 || n != 8 || key[0] != 0xE804 || key[1] != 0xE815 || key[2] != 0xE80F || key[4])
        return 0;
    u32 s = key[3] - 0xE800u;
    return s < 16 && slot_pkg[s] ? s + 1 : 0;
}
void stub_desc(u32 h, u8 *info) {
    memset(desc_info, 0, sizeof desc_info);
    *(u32 *)(desc_info + 0x14) = slot_len[h - 1] + 16;
    *(u32 *)(desc_info + 0x1C) = 16;
    *(u32 *)(desc_info + 0x24) = (u32)slot_pkg[h - 1] - 16;
    memcpy(info, desc_info, sizeof desc_info);
}

static void put(u8 *p, u32 v) { memcpy(p, &v, 4); }
static u32 make(u8 *p, u32 size, u32 bss, const u32 *fix, u32 n) {
    memset(p, 0xA5, 32 + size);
    memcpy(p, "EV2I", 4); put(p + 4, 0x00200002); put(p + 8, size); put(p + 12, 4);
    put(p + 16, bss); put(p + 20, n); put(p + 24, 32 + size); put(p + 28, 0);
    memcpy(p + 32, app_image, app_image_end - app_image);
    memcpy(p + 32 + size, fix, n * 4);
    return 32 + size + n * 4;
}
static u32 std(u8 *p, u32 size, u32 bss) {
    u32 f[3] = {(u32)app_fix_a, (u32)app_fix_b, (u32)app_fix_c};
    return make(p, size, bss, f, 3);
}
static void header(u8 *p, u32 ver, u32 len) {
    memcpy(p, "EVAP", 4); put(p + 4, ver); put(p + 8, len);
    for (int i = 0; i < 72; i++) p[12 + i] = i + 1;
}
static void reset_state(void) {
    memset(start + 0xF00, 0, 0x100);
    memset(start + 0x2F00, 0xCC, 0x100);          /* guard below scratch */
    memset(SCRATCH, 0xCC, SCR + 0x100);           /* and above */
    memset(&probe, 0, sizeof probe);
    W(0xF00) = (u32)&probe;
    W(0x2500 + 40) = TOTAL;
    W(0x2500 + 8) = 0;
}
static int all(const u8 *p, u32 n, u8 v) { while (n--) if (*p++ != v) return 0; return 1; }
static int idle(void) { return !W(0xFF4) && !W(0xFF8); }
static int guards(void) { return all(start + 0x2F00, 0x100, 0xCC) && all(SCRATCH + SCR, 0x100, 0xCC); }
static int launched(u32 r, u32 bss) {
    u32 b = (u32)SCRATCH;
    return r == 0x1234 && probe.a[0] == (u32)start + 0xF00 && probe.a[1] == b &&
        probe.a[2] == b + 0x10000 + bss && probe.a[3] == b + SCR &&
        probe.r9 == 0x59 && probe.data == b + (u32)app_fix_c && probe.self == probe.data &&
        probe.bss == b + 0x10000 && !probe.bss_or && idle() && guards();
}
static u32 run(u8 *p, u32 n) { return guarded_call(run_ev2i, (u32)p, n); }

static void reject(const char *name, u32 off, u32 val) {
    u32 n = std(pkg, 0x100, 64);
    put(pkg + off, val);
    reset_state();
    check(run(pkg, n) == 0 && idle() && !probe.a[0] && all(SCRATCH, SCR, 0xCC), name);
}

static u8 *nest_pkg; static u32 nest_len, r_ev, r_slot;
static void nest(void) {
    if (nested++) return;
    r_ev = guarded_call(run_ev2i, (u32)nest_pkg, nest_len);
    r_slot = guarded_call(dynamic_run_slot, 3, 0) | guarded_call(dynamic_run_slot, 1, 0);
}

int main(void) {
    u32 n, r;
    /* EV2I direct launches: small, maximal, unaligned source, bss 0. */
    n = std(pkg, 0x100, 64); reset_state(); r = run(pkg, n);
    check(launched(r, 64), "small");
    check(all(SCRATCH + 0x10040, 0xEFC0, 0xCC), "only bss_size zeroed");
    check(((probe.sp + 40) & 7) == 0, "stack aligned at entry");
    check(run(pkg, n + 100) == 0x1234, "larger bound ok");
    n = std(pkg, 0x10000, 0xF000); reset_state(); r = run(pkg, n);
    check(launched(r, 0xF000), "max image and bss");
    check(SCRATCH[0xFFFF] == 0xA5, "last image byte");
    n = std(pkg, 0x100, 0); reset_state(); r = run(pkg, n);
    check(launched(r, 0), "bss 0");
    for (shift = 1; shift < 4; shift++) {
        n = std(pkg + shift, 0x100, 64); reset_state(); r = run(pkg + shift, n);
        check(launched(r, 64), "unaligned container");
    }
    /* Maximum fixup table: every word relocated. Entry is `bx lr` pre-biased. */
    n = make(pkg, 0x10000, 0, 0, 0);
    memset(pkg + 32, 0, 0x10000);
    for (u32 i = 0; i < 0x4000; i++) put(pkg + 32 + 0x10000 + i * 4, i * 4);
    put(pkg + 20, 0x4000); put(pkg + 32 + 4, 0xBF004770u - (u32)SCRATCH);
    reset_state(); r = run(pkg, 0x20020);
    int ok = 1; for (u32 i = 0; i < 0x4000; i++) if (i != 1 && ((u32 *)SCRATCH)[i] != (u32)SCRATCH) ok = 0;
    check(ok && r == (u32)start + 0xF00 && idle() && guards(), "0x20020-byte container");
    reset_state(); check(run(pkg, 0x2001F) == 0 && all(SCRATCH, SCR, 0xCC), "max table truncated");
    put(pkg + 20, 0x4001); check(run(pkg, 0x20100) == 0, "too many fixups");

    /* Header rejects. */
    reject("magic", 0, 0x50415645); reject("version", 4, 0x00200001);
    reject("header_size", 4, 0x00240002); reject("flags", 28, 1);
    reject("image 0", 8, 0); reject("image unaligned", 8, 0xFE);
    reject("image big", 8, 0x10004); reject("image huge", 8, 0xFFFFFFFC);
    reject("entry odd", 12, 5); reject("entry end", 12, 0x100); reject("entry huge", 12, 0xFFFFFFFE);
    reject("bss unaligned", 16, 4); reject("bss big", 16, 0xF008); reject("bss huge", 16, 0xFFFFFFF8);
    reject("fixups past bound", 20, 4); reject("fixup count huge", 20, 0x40000000);
    reject("fixup count max", 20, 0xFFFFFFFF);
    reject("fixup_offset low", 24, 0x20); reject("fixup_offset high", 24, 0x124);
    reject("fixup_offset huge", 24, 0xFFFFFFFC);
    /* Fixup table rejects; the bad entry is last, so nothing may be written. */
    reject("fixup unaligned", 0x120 + 8, (u32)app_fix_c + 2);
    reject("fixup duplicate", 0x120 + 8, (u32)app_fix_b);
    reject("fixup descending", 0x120 + 8, 0);
    reject("fixup at end", 0x120 + 8, 0x100); reject("fixup huge", 0x120 + 8, 0xFFFFFFFC);
    n = std(pkg, 0x100, 0);
    for (u32 i = 0; i < n; i++) { reset_state(); if (run(pkg, i)) { check(0, "truncated"); break; } }
    check(1, "truncation sweep");
    reset_state(); W(0x2528) = SCR; check(run(pkg, n) == 0 && idle(), "no scratch");
    reset_state(); W(0xFF8) = 1;
    check(run(pkg, n) == 0 && W(0xFF8) == 1, "busy keeps owner's flag");

    /* Core-only resident (header total < scratch) lazily allocates scratch. */
    reset_state(); W(0x2528) = 0x3000; W(0xF84) = 0; W(0xF88) = 0;
    stub_alloc_count = 0;
    n = std(pkg, 0x100, 64); r = run(pkg, n);
    check(r == 0x1234 && probe.a[1] == (u32)stub_scratch &&
          W(0xF84) == (u32)stub_scratch && W(0xF88) == (u32)stub_scratch &&
          stub_alloc_count == 1 && idle() && guards(), "lazy scratch alloc");
    memset(&probe, 0, sizeof probe);
    r = run(pkg, n);
    check(r == 0x1234 && probe.a[1] == (u32)stub_scratch &&
          stub_alloc_count == 1, "lazy scratch cached");

    /* Archive scan: slots 1 raw, 2 max raw, 3 EV2I, the rest invalid. */
    static u8 a[0x200] __attribute__((aligned(4))), e[0x300] __attribute__((aligned(4))), b[4][0x100];
    u32 rn = raw_app_end - raw_app;
    memcpy(a + 84, raw_app, rn); header(a, 1, rn); slot_pkg[1] = a; slot_len[1] = 84 + rn;
    memcpy(pkg + 84, raw_app, rn); header(pkg, 1, 0x10000); slot_pkg[2] = pkg; slot_len[2] = 84 + 0x10000;
    n = std(e + 84 + 1, 0x100, 64); header(e + 1, 2, n); slot_pkg[3] = e + 1; slot_len[3] = 84 + n;
    header(b[0], 3, 16); slot_pkg[4] = b[0]; slot_len[4] = 100;
    header(b[1], 1, 17); slot_pkg[5] = b[1]; slot_len[5] = 100;
    header(b[2], 1, 0); slot_pkg[6] = b[2]; slot_len[6] = 100;
    header(b[3], 2, 0xFFFFFFF0); slot_pkg[7] = b[3]; slot_len[7] = 100;
    slot_pkg[8] = b[0]; slot_len[8] = 84; slot_pkg[9] = b[0]; slot_len[9] = 10;
    reset_state(); W(0x2508) = 2; W(0xFF8) = 1;
    guarded_call(dynamic_scan, 0, 0);
    check(W(0xFF0) == 3 && W(0xF30) == 5 && idle(), "scan counts");
    u8 *c = start + 0x2580 + 2 * 72;
    ok = 1; for (int k = 0; k < 3; k++) for (int i = 0; i < 72; i++)
        if (c[k * 72 + i] != (i == 65 ? k + 1 : i + 1)) ok = 0;
    check(ok, "catalog copies");
    W(0x2508) = 31; guarded_call(dynamic_scan, 0, 0); check(W(0xFF0) == 1, "catalog capacity");
    W(0x2508) = 32; guarded_call(dynamic_scan, 0, 0); check(W(0xFF0) == 0, "catalog full");

    /* Archive launches. */
    reset_state(); r = guarded_call(dynamic_run_slot, 1, 0);
    check(r == 0x4321 && probe.a[1] == (u32)SCRATCH && idle() && guards(), "v1 raw");
    reset_state(); r = guarded_call(dynamic_run_slot, 2, 0);
    check(r == 0x4321 && idle() && guards() && all(SCRATCH + 0x10000, 0xF000, 0xCC), "v1 max raw");
    check(!memcmp(SCRATCH, pkg + 84, 0x10000), "v1 full copy");
    header(pkg, 1, 0x10001); slot_len[2] = 84 + 0x10001; reset_state();
    check(guarded_call(dynamic_run_slot, 2, 0) == 0 && idle(), "v1 too large");
    reset_state(); r = guarded_call(dynamic_run_slot, 3, 0);
    check(launched(r, 64), "v2 archive");
    for (u32 s = 4; s < 11; s++) {
        reset_state(); check(guarded_call(dynamic_run_slot, s, 0) == 0 && idle(), "bad slot");
    }
    n = std(pkg + 84, 0x10000, 0xF000); header(pkg, 2, n); slot_len[2] = 84 + n; reset_state();
    check(launched(guarded_call(dynamic_run_slot, 2, 0), 0xF000), "v2 archive max image");
    put(pkg + 84 + 28, 1); reset_state();
    check(guarded_call(dynamic_run_slot, 2, 0) == 0 && idle(), "v2 malformed clears state");
    header(pkg, 2, 0x20021); slot_len[2] = 84 + 0x20021; reset_state();
    check(guarded_call(dynamic_run_slot, 2, 0) == 0 && idle(), "v2 too large");

    /* Nesting from an EV2I built-in, a v2 archive app and a v1 archive app. */
    nest_pkg = e + 85; nest_len = slot_len[3] - 84;
    for (int k = 0; k < 3; k++) {
        reset_state(); probe.cb = (u32)nest; r_ev = r_slot = 99; nested = 0;
        r = k == 0 ? run(nest_pkg, nest_len) : guarded_call(dynamic_run_slot, k == 1 ? 3 : 1, 0);
        check(r == (k == 2 ? 0x4321 : 0x1234) && nested == 1 && !r_ev && !r_slot && idle(), "nested rejected");
    }
    semi(4, fails ? "loader tests FAILED\n" : "loader tests passed\n");
    { static char m[] = "checks: 000\n"; u32 v = checks; for (int i = 10; i > 7; i--) { m[i] = '0' + v % 10; v /= 10; } semi(4, m); }
    quit(fails != 0);
    return 0;
}
static void fault(void) { semi(4, "FAULT\n"); quit(2); }
void reset(void) { main(); }
__attribute__((section(".vectors"), used)) static void *const vec[16] = {
    (void *)0x10180000, reset, fault, fault, fault, fault, fault, fault,
    0, 0, 0, fault, fault, 0, fault, fault };
