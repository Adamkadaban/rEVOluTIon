/* On-target tests for evoker/sdk/app_loader.c (QEMU mps2-an505, Cortex-M33).
 * The real loader runs against an archive and a heap laid out like the OS's. */
#include <stdint.h>
#include <string.h>
#include "../../api/evo_api.h"

#define RESIDENT 0x10100000u
#define ARCHIVE  0x38100000u            /* -DARCHIVE_BASE and -DARCHIVE_END in run.sh */
#define ARCHIVE_SIZE 0x80000u
#define HEAP     ((volatile u32 *)0x38180000u)
#define ARENA    0x38188000u
#define ARENA_SIZE 0x10000u
#define W(off)   (*(volatile u32 *)(RESIDENT + (off)))
#define API      ((AppAPI *)(RESIDENT + 0xF00))
#define CATALOG(i) ((const u8 *)(RESIDENT + 0x2580 + 72 * (i)))
#define HEADER   596                    /* package, launcher entry and icon */
#define CLOBBERED 0xBADC0DE5u

extern const u8 app_file[], app_file_end[];
__asm__(".section .rodata\n.balign 4\n.global app_file, app_file_end\n"
        "app_file: .incbin \"app.evapp\"\napp_file_end:\n"
        ".section .resident, \"awx\"\nresident: .space 0x1100\n"
        ".incbin \"app_loader.bin\"\n.org resident + 0x7280\n.previous\n");

typedef struct { u32 text, ram, stack, low, high, bad; int (*hook)(int); } Report;
static Report report;
static u32 fails, checks, events, allocs, archive_low, collected;
static const char *shown, *presented;

static int semi(int op, const void *arg)
{
    register int r0 __asm__("r0") = op;
    register const void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory", "cc");
    return r0;
}
static void quit(int bad) { u32 a[2] = {0x20026, (u32)bad}; semi(0x20, a); for (;;) ; }
static void check(int ok, const char *name)
{
    checks++;
    if (!ok) { fails++; semi(4, "FAIL "); semi(4, name); semi(4, "\n"); }
}

/* guarded(fn, a, b, c): call with known r4-r11 and check that they survive. */
u32 guarded(u32 fn, u32 a, u32 b, u32 c);
__asm__(".text\n.thumb_func\n.global guarded\nguarded:\n push {r3-r11, lr}\n mov r12, r0\n"
        " mov r0, r1\n mov r1, r2\n mov r2, r3\n"
        " .irp n,4,5,6,7,8,9,10,11\n mov r\\n, #(0x50 + \\n)\n .endr\n orr r12, #1\n blx r12\n"
        " .irp n,4,5,6,7,8,9,10,11\n cmp r\\n, #(0x50 + \\n)\n bne 1f\n .endr\n pop {r3-r11, pc}\n"
        "1: ldr r0, =0xBADC0DE5\n pop {r3-r11, pc}\n .ltorg\n");
static u32 loader(u32 entry, u32 a, u32 b, u32 c) { return guarded(RESIDENT + 0x1100 + 4 * entry, a, b, c); }

/* Archive records, as the OS writes them: data, then this. */
typedef struct { u32 magic, status, unused, class, length, inner, name_bytes; u16 name[8]; } Record;
static void token(u16 *out, const char *name)
{
    for (; *name; name++) *out++ = *name <= '9' ? 0xE401 + *name - '0' : 0xE800 + *name - 'A';
    *out = 0;
}
static u8 *add(const char *name, const void *data, u32 size)
{
    Record *r = (Record *)archive_low - 1;
    memset(r, 0, sizeof *r);
    r->magic = 0x23455432; r->status = 0xFF; r->class = 0x11; r->inner = 8;
    r->length = size + 8; r->name_bytes = 2 * strlen(name);
    u16 key[9]; token(key, name); memcpy(r->name, key, r->name_bytes);
    archive_low = ((u32)r - r->length) & ~3u;
    if (data) memcpy((u8 *)archive_low + 8, data, size);
    return (u8 *)archive_low + 8;
}
static Record *find(const u16 *key, u32 bytes)
{
    for (u32 end = ARCHIVE + ARCHIVE_SIZE; end > archive_low;) {
        Record *r = (Record *)end - 1;
        if (r->status == 0xFF && r->name_bytes == bytes && !memcmp(r->name, key, bytes)) return r;
        end = ((u32)r - r->length) & ~3u;
    }
    return 0;
}
static u32 live(const char *name) { u16 key[9]; token(key, name); return find(key, 2 * strlen(name)) != 0; }

/* Firmware calls. */
static u32 small_heap[1024], small_used, small_blocks[64], small_count, small_freed;
static u32 fw_alloc(u32 type, u32 size)
{
    check(type < 4, "moves the resident");
    if (type == 3 || size < 64) {       /* the OS's list of variables, and its entries */
        u32 *block = small_heap + small_used;
        memset(block, 0xCC, size);
        small_used += (size + 3) / 4;
        small_blocks[small_count] = (u32)block;
        return (u32)&small_blocks[small_count++];
    }
    allocs++;
    if (type != 1 || size > ARENA_SIZE) return 0;
    memset((void *)ARENA, 0xCC, ARENA_SIZE);
    return 0x77;
}
static u32 fw_resolve(u32 h) { return h == 0x77 ? ARENA + 4 : 0; }
static void fw_free(u32 h)
{
    if (h == 0x77) { allocs--; return; }
    small_freed++;
    check(*(u32 *)h < RESIDENT, "moves the resident");
}
static u32 fw_lookup(u32 class, const u16 *key, u32 bytes) { return class == 0x11 ? (u32)find(key, bytes) : 0; }
static void fw_describe(const Record *r, u32 *info)
{
    info[5] = r->length; info[7] = r->inner; info[9] = ((u32)r - r->length) & ~3u;
}
static void fw_retire(u32 class, const u16 *key, u32 bytes, u32 collect)
{
    Record *r = find(key, bytes);
    if (class == 0x11 && r) r->status = 0;
    if (collect) { collected++; if (!presented) collected = 99; }
}
static void fw_create(u32 class, const u16 *key, u32 bytes, u32 size, u32 inner, u32 gc, void *info)
{
    char name[9]; (void)info;
    for (u32 i = 0; i < bytes / 2; i++) name[i] = key[i] < 0xE800 ? '0' + key[i] - 0xE401 : 'A' + key[i] - 0xE800;
    name[bytes / 2] = 0;
    if (class == 0x11 && inner == 8 && !gc) memset(add(name, 0, size), 0xFF, size);
}
static void fw_write(u32 class, const u16 *key, u32 bytes, u32 offset, const void *data, u32 size)
{
    Record *r = find(key, bytes); (void)class;
    memcpy((u8 *)(((u32)r - r->length) & ~3u) + offset, data, size);
}

/* The OS's list of variables in RAM: handles of entries with a name each. */
#define VARIABLES (*(u32 **)0x38180100u)
static u32 list_words[36] = {0, 4 * 35, 32, 0x140}, *list_data = list_words, entries[32][11], entry_at[32], deleted;
static void list_add(const char *name, int class, int archived)
{
    u32 n = list_words[0];
    memset(entries[n], 0, sizeof entries[n]);
    u8 *e = (u8 *)entries[n];
    e[0] = e[1] = class; e[4] = archived; e[9] = strlen(name); entries[n][3] = 0x535234;
    token((u16 *)(entries[n] + 6), name);
    entry_at[n] = (u32)e; list_words[3 + n] = (u32)&entry_at[n]; list_words[0]++;
}
static int listed(const char *name)
{
    u16 key[9]; token(key, name);
    for (u32 i = 0; i < list_words[0]; i++) {
        const u8 *e = *(const u8 **)list_words[3 + i];
        if (e[9] == strlen(name) && !memcmp(e + 24, key, 2 * e[9])) return 1;
    }
    return 0;
}
/* Like the OS: does nothing for an entry whose file is gone. */
static void fw_var_delete(const u16 *key, u32 class, u32 flag)
{
    u32 bytes = 0;
    while (key[bytes / 2]) bytes += 2;
    Record *r = find(key, bytes);
    if (!r) return;
    for (u32 i = 0; i < list_words[0]; i++) {
        const u8 *e = *(const u8 **)list_words[3 + i];
        if (e[0] != class || memcmp(e + 24, key, 2 * e[9]) || key[e[9]]) continue;
        for (; i < list_words[0] - 1; i++) list_words[3 + i] = list_words[4 + i];
        list_words[0]--; deleted += flag; r->status = 0;
        return;
    }
}

/* The AppAPI calls that the loader makes. */
static void api_clear(u16 color) { (void)color; events = events * 10 + 2; }
static void api_text(int x, int y, const char *s, u16 color, int scale)
{
    (void)x; (void)color; (void)scale;
    if (y == 104) shown = s;
}

static void api_present(void) { presented = shown; }
static u16 api_key(void) { return 0; }
static u16 api_wait(void) { return K_ENTER; }
static int api_down(u16 key) { (void)key; return 0; }
static void api_delay(u32 ms) { (void)ms; }
static void release(void) { events = events * 10 + 1; }
static void restore(void) { events = events * 10 + 4; }
static u32 run(u32 index)
{
    events = 0; shown = presented = 0; memset(&report, 0, offsetof(Report, hook));
    return loader(1, index, (u32)release, (u32)restore);
}

static u8 copy[0x4000] __attribute__((aligned(4)));
static u32 app_size;
static void put(u32 off, u32 value) { memcpy(copy + off, &value, 4); }
static void reset_archive(void) { memset((void *)ARCHIVE, 0xFF, ARCHIVE_SIZE); archive_low = ARCHIVE + ARCHIVE_SIZE; }
static void only(const char *name, u32 size) { reset_archive(); add(name, copy, size); loader(0, 0, 0, 0); }
static void fresh(void) { memcpy(copy, app_file, app_size); }
static void rejects(const char *what, u32 off, u32 value)
{
    fresh(); put(HEADER + off, value); only("BAD", app_size);
    check(run(0) == 0 && shown && !report.text && !allocs, what);
}

static u32 nested_result, stack_floor;
static int nest(int x) { nested_result = run(0); return x; }
static int save_file(int x) { (void)x; return (int)loader(3, (u32)"SAVE1", (u32)"abcdef", 6); }
static int big_file(int x) { return x + (int)loader(3, (u32)"HUGE1", ARCHIVE, 0x58000); }
static int small_file(int x) { return x + (int)loader(3, (u32)"SMALL1", ARCHIVE, 0x2000); }
static int delete_files(int x)
{
    loader(4, (u32)"OLD1", 0, 0); loader(4, (u32)"OLD2", 0, 0);
    return x + (int)deleted;            /* nothing may move while the app runs */
}
static int smash(int x) { *(u32 *)report.high = 0; return x; }

int main(void)
{
    app_size = app_file_end - app_file;
    void **fw = (void **)(RESIDENT + 0x23F0);
    fw[3] = fw_alloc; fw[4] = fw_resolve; fw[5] = fw_free; fw[7] = fw_lookup; fw[8] = fw_describe;
    fw[9] = fw_retire; fw[10] = fw_create; fw[11] = fw_write; fw[15] = fw_var_delete;
    VARIABLES = (u32 *)&list_data;
    API->clear = api_clear; API->draw_text_center = api_text; API->present = api_present;
    API->wait_key = api_wait; API->poll_key = api_key; API->key_down = api_down;
    API->delay_ms = api_delay; API->uninstall = (void *)&report;
    HEAP[5] = ARENA; HEAP[6] = ARENA + ARENA_SIZE;

    /* The list: apps are found by content, sorted by title, whatever their name. */
    reset_archive(); fresh();
    copy[12] = 'Z'; add("AAA", copy, app_size);
    add("NOTES", "just a text file, nothing else", 30);
    copy[12] = 'B'; add("OLD", copy, app_size); find((u16[]){0xE80E, 0xE80B, 0xE803}, 6)->status = 0;
    copy[12] = 'M'; add("X9", copy, app_size);
    copy[12] = 'A'; u8 *first = add("LASTONE", copy, app_size);
    add("SHORT", copy, HEADER);
    loader(0, 0, 0, 0);
    check(API->app_count == 3 && CATALOG(0)[0] == 'A' && CATALOG(1)[0] == 'M' && CATALOG(2)[0] == 'Z', "sorted list");

    /* A normal launch. */
    check(run(0) == 0x1234 && !report.bad && !allocs && !shown, "runs");
    check(report.text > (u32)first && report.text < (u32)first + app_size, "code runs in place");
    check(report.ram >= ARENA && report.stack > report.high && report.stack < ARENA + ARENA_SIZE &&
          report.high - report.low > 0x8000, "RAM layout");
    check(events == 2, "keeps the back buffer");
    check(run(0) == 0x1234 && !report.bad, "data is fresh on every launch");
    check(run(3) == 0 && !report.text, "index out of range");
    report.hook = nest;
    check(run(1) == 7 && nested_result == 0 && !allocs && !W(0xFF8), "no nested apps");

    /* Files, from a running app and on their own. */
    report.hook = save_file; u32 size = 0;
    check(run(2) == 0, "app writes a file");
    const char *data = (const char *)loader(2, (u32)"SAVE1", (u32)&size, 0);
    check(size == 6 && !memcmp(data, "abcdef", 6), "file_find");
    check(loader(3, (u32)"save1", (u32)"xy", 2) == 0, "replace");
    data = (const char *)loader(2, (u32)"SAVE1", (u32)&size, 0);
    check(size == 2 && data[1] == 'y', "replaced");
    check((int)loader(3, (u32)"1BAD", (u32)"xy", 2) == -1 && (int)loader(3, (u32)"NINECHARS", (u32)"xy", 2) == -1 &&
          (int)loader(3, (u32)"SAVE1", (u32)"xy", 0) == -1, "bad file arguments");
    check((int)loader(3, (u32)"SAVE1", ARCHIVE, ARCHIVE_SIZE - 0x10000) == -2 && live("SAVE1"), "full archive keeps the old file");
    check(loader(4, (u32)"SAVE1", 0, 0) == 0 && !live("SAVE1") && (int)loader(4, (u32)"SAVE1", 0, 0) == -1, "file_delete");
    check(!collected, "no collection with free space");

    /* Listing skips deleted files, other classes and names that apps cannot write. */
    reset_archive(); add("LEVEL1", "one", 3); add("GONE", "x", 1); add("B2", "three", 5);
    add("ODD", "x", 1); add("CLASS", "x", 1); u16 key[9];
    token(key, "GONE"); find(key, 8)->status = 0; token(key, "CLASS"); find(key, 10)->class = 1;
    token(key, "ODD"); find(key, 6)->name[1] = 0xE300;
    u32 cursor = 0; char name[9];
    data = (const char *)loader(6, (u32)&cursor, (u32)name, (u32)&size);
    check(data && size == 3 && !strcmp(name, "LEVEL1") && !memcmp(data, "one", 3), "first file");
    check(loader(3, (u32)"NEW9", (u32)"added", 5) == 0, "write while listing");
    data = (const char *)loader(6, (u32)&cursor, (u32)name, 0);
    check(data && !strcmp(name, "B2") && !memcmp(data, "three", 5), "second file");
    check(loader(6, (u32)&cursor, (u32)name, 0) && !strcmp(name, "NEW9") &&
          !loader(6, (u32)&cursor, (u32)name, 0) && !loader(6, (u32)&cursor, (u32)name, 0), "end of the list");
    u32 space = loader(7, 0, 0, 0);
    check((int)loader(3, (u32)"FULL", ARCHIVE, space + 4) == -2 && loader(3, (u32)"FULL", ARCHIVE, space) == 0 &&
          loader(7, 0, 0, 0) == 0, "file_space is exact");

    /* Files that an app deleted leave the OS's list after it, and only those. */
    reset_archive(); fresh(); add("APP", copy, app_size); add("OLD1", "x", 1); add("OLD2", "x", 1); add("STAYS", "x", 1);
    list_add("OLD1", 0x11, 1); list_add("STAYS", 0x11, 1); list_add("INRAM", 0x11, 0); list_add("LIST", 1, 1);
    list_add("OLD2", 0x11, 1); list_add("APP", 0x11, 1);
    loader(0, 0, 0, 0); report.hook = delete_files;
    check(run(0) == 7 && deleted == 2 && events == 214, "deletes files");
    check(!listed("OLD1") && !listed("OLD2") && listed("STAYS") && listed("INRAM") && listed("LIST") && listed("APP"), "list of variables");
    report.hook = 0;

    /* New files get an entry on the OS's list after the app, so that computers see them. */
    reset_archive(); fresh(); add("APP", copy, app_size); list_words[0] = 0; list_add("APP", 0x11, 1);
    loader(0, 0, 0, 0); report.hook = save_file;
    check(run(0) == 0 && events == 214 && listed("SAVE1") && listed("APP") && list_words[0] == 2, "lists a new file");
    const u8 *raw = (const u8 *)find((u16[]){0xE812, 0xE800, 0xE815, 0xE804, 0xE402}, 10) - (16 + 6 + 8);
    check(!memcmp((void *)(((u32)raw & ~3u) + 8), "EVF1\0\0\0\0\0\0\0\0\0\0\0\0abcdef", 22), "header of a file");
    const u8 *e = *(const u8 **)list_words[3];
    check(e[0] == 0x11 && e[1] == 0x11 && e[4] == 1 && e[8] == 1 && e[9] == 5 && !e[34] && !e[35] && *(const u32 *)(e + 12) == 0x535234, "entry");
    check(run(0) == 0 && events == 2 && list_words[0] == 2, "lists it once");
    /* Not EVOKER's own files, nor those that a computer could not list. */
    add("EVOA", "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 16); add("PY2RAM", "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 16);
    add("BADNAME", "EVS1PHOBOS1\0\0\0\0\0\0", 17); add("SHORT", "123456789", 9);
    report.hook = 0; run(0);
    check(list_words[0] == 2 && events == 2, "leaves other files alone");
    add("TINY", "12345678", 8); run(0);
    check(list_words[0] == 3 && listed("TINY"), "lists a short file");
    /* The list grows before it is full. Old lists above the resident stay. */
    for (int above = 0; above < 2; above++) {
        u32 *list = above ? (u32 *)HEAP + 256 : list_words;
        list_data = list_words; list_words[0] = 0; list_add("APP", 0x11, 1); list_add("TINY", 0x11, 1);
        while (list_words[0] < 30) list_add("FILLER", 0x11, 1);
        memcpy(list, list_words, sizeof list_words);
        list_data = list; small_freed = 0; VARIABLES = (u32 *)&list_data;
        run(0);
        const u32 *grown = (const u32 *)*VARIABLES;
        check(grown[0] == 31 && grown[1] == 4 * 45 && grown[2] == 42 && small_freed == !above &&
              grown[3 + 30] == list_words[3 + 29], "grows the list");
    }
    list_data = list_words;
    VARIABLES = (u32 *)&list_data;

    /* The launcher deletes files itself and then asks for the same cleaning up. */
    reset_archive(); fresh(); add("APP", copy, app_size); add("OTHER", copy, app_size); add("OLD1", "x", 1); add("STAYS", "x", 1);
    list_words[0] = 0; list_add("OLD1", 0x11, 1); list_add("OTHER", 0x11, 1); list_add("STAYS", 0x11, 1);
    loader(0, 0, 0, 0); u32 unused = loader(8, 0, 0, 0);
    check(API->app_count == 2 && unused == archive_low - ARCHIVE - 0x10000, "free space");
    loader(4, (u32)"OLD1", 0, 0); loader(4, (u32)"OTHER", 0, 0);
    check(loader(8, 0, 0, 0) == unused + app_size + 1 + 2 * (8 + 44), "free space counts deleted files");
    check(run(~0u) == 0 && events == 14 && API->app_count == 1 && !report.text && !W(0xFF8), "refresh");
    check(list_words[0] == 1 && listed("STAYS") && live("APP") && live("STAYS"), "refresh cleans the list");

    /* Too much stack is reported. */
    report.hook = smash; run(0);
    check(shown && !allocs, "stack overflow");
    report.hook = 0;

    /* A direct-screen app gives the back buffer away for the launch. */
    fresh(); put(HEADER + 40, 1); only("DIRECT", app_size);
    check(run(0) == 0x1234 && events == 124, "direct screen");

    /* Not enough memory. */
    fresh(); put(HEADER + 20, 0xF000); only("BIG", app_size);
    check(run(0) == 0 && shown && !allocs, "needs more RAM");

    /* Damaged and foreign files. */
    fresh(); put(4, 2); only("V2", app_size);
    check(API->app_count == 1 && run(0) == 0 && shown && !report.text, "old format is refused");
    u32 text = ((const u32 *)(app_file + HEADER))[2];
    rejects("image magic", 0, 0); rejects("image version", 4, 0x00400002);
    rejects("text size", 8, text + 0x1000); rejects("huge text", 8, 0xFFFFFFFC); rejects("odd data", 12, 3);
    rejects("huge BSS", 16, 0x40000000); rejects("huge stack", 24, 0x7FFFFFFC);
    rejects("entry outside", 28, text); rejects("odd entry", 28, 1); rejects("no stack", 24, 0); rejects("GOT outside", 32, 0x10000);
    rejects("relocation count", 36, 0x40000000); rejects("unknown flags", 40, 2);
    fresh(); put(app_size - 4, 0x8000); only("BAD", app_size);
    check(run(0) == 0 && shown && !report.text && !allocs, "relocation outside data");
    for (u32 n = 0; n < app_size; n += 60) {
        fresh(); only("CUT", n ? n : 1);
        if (run(0) || report.text || allocs) { check(0, "truncated file"); break; }
    }

    /* Collect the space of replaced files after an app, when little is left. */
    fresh(); only("APP", app_size);
    add("DEAD", 0, 0x20000); u16 dead[5]; token(dead, "DEAD"); find(dead, 8)->status = 0;
    add("LIVE", 0, 0x80000 - 0x20000 - 0x12000 - app_size);
    check(run(0) == 0x1234 && collected == 1 && live("LIVE") && live("APP"), "collects");

    /* Collecting never touches a user's file, whatever its name. */
    reset_archive(); fresh(); add("APP", copy, app_size); add("EVGC", "mine", 4); add("EVGC0", "mine", 4);
    add("DEAD", 0, 0x20000); find(dead, 8)->status = 0; add("LIVE", 0, 0x80000 - 0x20000 - 0x12000 - app_size);
    loader(0, 0, 0, 0); collected = 0;
    check(run(0) == 0x1234 && collected == 1 && live("EVGC") && live("EVGC0"), "collects beside a file of that name");

    /* A file that did not fit asks for a collection, even with some space left. */
    reset_archive(); add("APP", copy, app_size); add("DEAD", 0, 0x20000); find(dead, 8)->status = 0;
    loader(0, 0, 0, 0); collected = 0; run(0);
    check(!collected, "enough space");
    report.hook = big_file; run(0);
    check(collected == 1, "collects for a file that did not fit"); report.hook = 0;

    /* Even a little dead space is collected if that makes the file fit, and only then. */
    for (u32 dead_size = 0x1000; dead_size <= 0x3000; dead_size += 0x2000) {
        reset_archive(); add("APP", copy, app_size); add("DEAD", 0, dead_size); find(dead, 8)->status = 0;
        add("LIVE", 0, archive_low - ARCHIVE - 0x10000 - 0x800);
        loader(0, 0, 0, 0); collected = 0; report.hook = small_file; run(0); report.hook = 0;
        check(collected == (dead_size == 0x3000), "collects only if it helps");
    }

    /* Uninstall. */
    list_words[0] = 0; list_add("ONE", 0x11, 1); list_add("DOOMA", 0x11, 1); list_add("KEEP", 0x11, 1);
    fresh(); reset_archive(); add("ONE", copy, app_size); add("DOOMA", "EWD1....", 8); add("DOOMS3", "EVS1....", 8);
    add("DOOMB", "from doom import *", 18);
    add("DOOMY", "x", 1); add("EVOKERCF", "EVKC....", 8); put(4, 1); add("TWO", copy, app_size); add("KEEP", "x", 1);
    loader(5, 0, 0, 0);
    check(!live("ONE") && !live("TWO") && !live("DOOMA") && !live("DOOMS3") && !live("EVOKERCF") && live("KEEP") && live("DOOMY") && live("DOOMB"), "uninstall");
    check(list_words[0] == 1 && listed("KEEP"), "uninstall cleans the list");

    (void)stack_floor;
    semi(4, fails ? "loader tests FAILED\n" : "loader tests passed\n");
    { static char m[] = "checks: 000\n"; u32 v = checks; for (int i = 10; i > 7; i--) { m[i] = '0' + v % 10; v /= 10; } semi(4, m); }
    quit(fails != 0);
    return 0;
}
static void fault(void) { semi(4, "FAULT\n"); quit(2); }
void reset(void) { main(); }
extern u32 stack_top[];
__attribute__((section(".vectors"), used)) static void *const vec[16] = {
    stack_top, reset, fault, fault, fault, fault, fault, fault,
    0, 0, 0, fault, fault, 0, fault, fault };
