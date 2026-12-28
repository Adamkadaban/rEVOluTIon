/* App loader and archive files, for the resident core.
 *
 * Every app is one archive file. Its name does not matter, only its contents:
 *   "EVAP" | version | image bytes | launcher entry (72 bytes) | 16x16 icon | EVXA image
 *
 * An app runs its code and constants straight from the archive, as CE flash
 * applications do. Only its data, BSS, heap and stack use RAM: one block of all
 * the free main heap, given back when the app returns.
 *
 * App code is position independent (GCC -msingle-pic-base), because archive
 * records can move. Only RAM words hold addresses, and they are relocated on
 * every launch: link addresses from TEXT_LINK select the archive image and
 * addresses from RAM_LINK select the RAM block.
 *
 * Built as one position-independent blob at evopack.APP_LOADER_OFF. The branch
 * table at the start is the only interface to the assembly resident.
 */
#include "evo_api.h"

#define FW_SLOTS_OFF     0x23F0u        /* resolver.S */
#define API_TABLE_OFF    0x0F00u
#define APP_ACTIVE_OFF   0x0FF8u        /* runtime.S rt_app_active */
#define FILES_GONE_OFF   0x0FF0u        /* runtime.S rt_files_gone */
#define ROOM_WANTED_OFF  0x0FF4u        /* runtime.S rt_room_wanted */
#define CATALOG_OFF      0x2580u
#define CATALOG_WORDS    18u            /* one launcher entry */
#define CATALOG_CAPACITY 32u
#define CATALOG_PACKAGE  17u            /* entry word: where the app is */

#define PACKAGE_MAGIC    0x50415645u    /* "EVAP" */
#define PACKAGE_VERSION  4u

#define EVXA_MAGIC       0x41585645u    /* "EVXA" */
#define EVXA_HEADER_SIZE 64u
#define TEXT_LINK        0x08000000u    /* api/app.ld */
#define RAM_LINK         0x20000000u
#define HEAP_RESERVE     0x2000u        /* left for the OS while an app runs */
#define ARENA_TYPE       1u             /* same upward heap as the back buffer */
#define STACK_MIN        0x400u
#define STACK_GUARD      0x5AFE57ACu    /* lowest word of the app's stack */

typedef struct {
    u32 magic;
    u16 version, header_size;
    u32 text_size, data_size, bss_size;
    u32 heap_min, stack_size;
    u32 entry;                          /* offset in text */
    u32 got;                            /* offset in RAM, loaded into r9 */
    u32 reloc_count;
    u32 flags;                          /* FLAG_* */
    u32 reserved[5];
} AppImage;

#define FLAG_DIRECT_SCREEN 1u           /* no back buffer: 150 KiB more heap */

typedef struct {
    u32 magic, version, size;
    u32 catalog[CATALOG_WORDS];
    u16 icon[16 * 16];
    AppImage image;
} Package;

#define PACKAGE_HEADER   596u

/* Word indexes in the resolved firmware table (resolver.S FW_OFF_*). */
enum {
    FW_ALLOC = 3, FW_RESOLVE = 4, FW_FREE = 5, FW_ARCHIVE_LOOKUP = 7,
    FW_ARCHIVE_DESC = 8, FW_ARCHIVE_RETIRE = 9, FW_ARCHIVE_CREATE = 10,
    FW_ARCHIVE_WRITE = 11, FW_VAR_DELETE = 15
};

/* Fixed on every supported OS. */
#ifndef HEAP_STATE
#define HEAP_STATE       0x2009B214u
#endif
#define HEAP ((volatile const u32 *)HEAP_STATE)
enum { HEAP_MAIN_END = 5, HEAP_DOWN_START = 6 };

#ifndef VARIABLES
#define VARIABLES        0x2009B250u    /* handle of the OS's list of variables */
#endif
typedef struct {
    u8 class, class2, pad[2];
    u8 archived, pad2[3], one, length;
    u16 pad3;
    u32 methods, value, unused;
    u16 name[];
} Variable;

#define ENTRY_TYPE       1u             /* for FW_ALLOC, as the OS uses them */
#define LIST_TYPE        3u             /* goes below the resident, which is running and must not move */
#define FILE_CLASS       0x11u
#define FILE_PREFIX      8u
#define FILE_NAME_MAX    8
#define FILE_SIZE_MAX    0xFFFFFu
/* Files that apps write start with this header, which they never see. When a computer
 * lists the files, the OS reads each one like a Python program, with the length of a
 * name in word 2, and the calculator resets if that is too long. Zeros are safe. */
#define FILE_MAGIC       0x31465645u    /* "EVF1" */
#define FILE_HEADER      16u
#ifndef ARCHIVE_BASE
#define ARCHIVE_BASE     0x00D00000u
#define ARCHIVE_END      0x01000000u
#endif
#define ARCHIVE_MAGIC    0x23455432u
#define ARCHIVE_SPARE    0x10000u       /* sector the OS needs to collect garbage */
#define ARCHIVE_ACTIVE   0xFFu
#define RECLAIM_BELOW    0x20000u       /* free space that triggers a collection */
#define RECLAIM_WORTH    0x8000u        /* dead space that makes it worthwhile */

/* Kept first by the linker script. Slot order is known to runtime.S. */
__asm__(
    ".section .text.entry, \"ax\", %progbits\n"
    ".thumb\n.syntax unified\n"
    "loader_table:\n"
    "    b.w app_scan\n"
    "    b.w app_run\n"
    "    b.w api_file_find\n"
    "    b.w api_file_write\n"
    "    b.w api_file_delete\n"
    "    b.w app_remove_all\n"
    "    b.w api_file_next\n"
    "    b.w api_file_space\n"
    "    b.w archive_free\n"
    ".thumb_func\n"
    "resident_base:\n"
    "    adr.w r0, loader_table\n"
    "    movw r1, #0x1100\n"                /* evopack.APP_LOADER_OFF */
    "    subs r0, r0, r1\n"
    "    bx lr\n"
    /* int app_enter(stack_top, regs): regs = entry, r9, then r0-r3. */
    ".thumb_func\n"
    "app_enter:\n"
    "    push {r4-r11, lr}\n"
    "    mov r4, sp\n"
    "    mov sp, r0\n"
    "    ldrd r12, r9, [r1], #8\n"
    "    ldmia r1, {r0-r3}\n"
    "    blx r12\n"
    "    mov sp, r4\n"
    "    pop {r4-r11, pc}\n"
    ".previous\n");

u8 *resident_base(void);
int app_enter(u32 stack_top, const u32 *regs);

static u32 fw(int index)
{
    return ((const u32 *)(resident_base() + FW_SLOTS_OFF))[index];
}

static AppAPI *api_table(void)
{
    return (AppAPI *)(resident_base() + API_TABLE_OFF);
}

static u32 relocate(u32 value, u32 text, u32 ram)
{
    if (value >= RAM_LINK) return value - RAM_LINK + ram;
    if (value >= TEXT_LINK) return value - TEXT_LINK + text;
    return value;                       /* undefined weak symbol */
}

static int valid(const AppImage *h, u32 avail)
{
    if (avail < EVXA_HEADER_SIZE || h->magic != EVXA_MAGIC || h->version != 1 ||
        h->header_size != EVXA_HEADER_SIZE || (h->flags & ~FLAG_DIRECT_SCREEN))
        return 0;
    u32 body = avail - EVXA_HEADER_SIZE;
    if ((h->text_size | h->data_size | h->bss_size | h->heap_min |
         h->stack_size | h->got) & 3)
        return 0;
    if (h->text_size > body || h->data_size > body - h->text_size ||
        h->reloc_count > (body - h->text_size - h->data_size) / 4)
        return 0;
    if (h->stack_size < STACK_MIN) return 0;
    if ((h->bss_size | h->heap_min | h->stack_size) >= 0x180000u) return 0;
    return h->entry < h->text_size && !(h->entry & 1) && h->got <= h->data_size;
}

static void show_error(const char *text)
{
    AppAPI *api = api_table();
    api->clear(0);
    api->draw_text_center(160, 104, text, 0xFFFF, 1);
    api->draw_text_center(160, 124, "PRESS A KEY", 0x8410, 1);
    api->present();
    api->wait_key();
}

/* Encode up to eight letters or digits as OS name tokens, zero terminated.
 * Returns the byte length without the terminator, or 0. */
static u32 encode_name(const char *name, u16 *out)
{
    u32 n = 0;
    for (; name[n]; n++) {
        u32 c = (u8)name[n];
        if (n == FILE_NAME_MAX) return 0;
        if (c - 'a' < 26u) c -= 'a' - 'A';
        if (c - 'A' < 26u) out[n] = (u16)(0xE800u + c - 'A');
        else if (n && c - '0' < 10u) out[n] = (u16)(0xE401u + c - '0');
        else return 0;
    }
    out[n] = 0;
    return n * 2;
}

typedef struct { u32 w[12]; } ArchiveInfo;

/* The archive is a pile of records that grows down from ARCHIVE_END. Each one
 * is its data, padded to words, and then this. */
typedef struct {
    u32 magic, status, unused, class, length, inner, name_bytes;
    u16 name[8];
} Record;

/* The next record down, or 0 where free space starts. `*end` moves to the
 * start of its data. */
static const Record *next_record(u32 *end)
{
    const Record *r = (const Record *)(*end - sizeof(Record));
    if ((u32)r < ARCHIVE_BASE || r->magic != ARCHIVE_MAGIC) return 0;
    u32 bytes = (r->length + 3) & ~3u;
    if (r->length > ARCHIVE_END || bytes > (u32)r - ARCHIVE_BASE) return 0;
    *end = (u32)r - bytes;
    return r;
}

static u32 free_space(void)
{
    u32 low = ARCHIVE_END;
    while (next_record(&low)) { }
    return low - ARCHIVE_BASE;
}

/* Skip the header of a file that an app wrote. */
static const u8 *contents(const u8 *data, u32 *size)
{
    if (*size <= FILE_HEADER || ((u32)data & 3) || *(const u32 *)data != FILE_MAGIC) return data;
    *size -= FILE_HEADER;
    return data + FILE_HEADER;
}

/* Returns the file's contents, or 0. */
static const u8 *find(const u16 *key, u32 bytes, u32 *size)
{
    ArchiveInfo info;
    u32 entry = ((u32 (*)(u32, const void *, u32))fw(FW_ARCHIVE_LOOKUP))(FILE_CLASS, key, bytes);
    if (!entry) return 0;
    for (u32 i = 0; i < 12; i++) info.w[i] = 0;
    ((void (*)(u32, void *))fw(FW_ARCHIVE_DESC))(entry, &info);
    u32 base = info.w[9], total = info.w[5], inner = info.w[7];
    if (!base || total <= inner) return 0;
    total -= inner;
    const u8 *data = contents((const u8 *)base + inner, &total);
    if (size) *size = total;
    return data;
}

static void store(const u16 *key, u32 bytes, const void *data, u32 size, u32 header)
{
    u32 prefix[2] = {1, 0x1101}, start[FILE_HEADER / 4] = {FILE_MAGIC, 0, 0, 0};
    typedef void (*create_fn)(u32, const void *, u32, u32, u32, u32, void *);
    typedef void (*write_fn)(u32, const void *, u32, u32, const void *, u32);
    write_fn write = (write_fn)fw(FW_ARCHIVE_WRITE);
    ((create_fn)fw(FW_ARCHIVE_CREATE))(FILE_CLASS, key, bytes, header + size, FILE_PREFIX, 0, 0);
    write(FILE_CLASS, key, bytes, 0, prefix, FILE_PREFIX);
    if (header) write(FILE_CLASS, key, bytes, FILE_PREFIX, start, header);
    write(FILE_CLASS, key, bytes, FILE_PREFIX + header, data, size);
}

/* A file name that is not in use, for a file that is deleted right away. */
static int unused_name(u16 *key)
{
    encode_name("EVGC0", key);
    for (u32 i = 0; i < 10; i++, key[4]++)
        if (!find(key, 10, 0)) return 1;
    return 0;
}

static void retire(const u16 *key, u32 bytes, u32 collect)
{
    ((void (*)(u32, const void *, u32, u32))fw(FW_ARCHIVE_RETIRE))(FILE_CLASS, key, bytes, collect);
}

__attribute__((used)) const void *api_file_find(const char *name, u32 *size)
{
    u16 key[FILE_NAME_MAX + 2];
    u32 bytes = encode_name(name, key);
    if (size) *size = 0;
    return bytes ? find(key, bytes, size) : 0;
}

__attribute__((used)) int api_file_delete(const char *name)
{
    u16 key[FILE_NAME_MAX + 2];
    u32 bytes = encode_name(name, key);
    if (!bytes || !find(key, bytes, 0)) return -1;
    retire(key, bytes, 0);
    *(volatile u32 *)(resident_base() + FILES_GONE_OFF) = 1;
    return 0;
}

/* Delete a file and its entry in the OS's list of variables. The OS moves its
 * heap, so no app may be running. */
static void delete_listed(const u16 *key, u32 bytes)
{
    ((void (*)(const u16 *, u32, u32))fw(FW_VAR_DELETE))(key, FILE_CLASS, 1);
    if (find(key, bytes, 0)) retire(key, bytes, 0);
}

/* The OS's list of variables: entry count, size in bytes, capacity, then a handle for
 * each entry. Returns 0 if it does not look like that. */
static u32 *variables(void)
{
    u32 *list = *(u32 **)*(const u32 *)VARIABLES;
    return list[0] <= list[2] && list[1] == 4 * (list[2] + 3) ? list : 0;
}

/* The OS also lists every variable in RAM, by name. Take deleted files off that
 * list; with a name on it that has no file, the OS sends broken directories. It
 * only removes entries of files that exist, so give it an empty one to delete. */
static void forget_deleted_files(void)
{
    volatile u32 *gone = (volatile u32 *)(resident_base() + FILES_GONE_OFF);
    for (u32 before = ~0u; *gone;) {
        const u32 *list = variables();
        u32 count = list ? list[0] : ~0u;
        *gone = 0;
        if (count >= before) return;
        before = count;
        for (u32 i = 0; i < count; i++) {
            const Variable *v = *(const Variable *const *)list[3 + i];
            u16 key[9];
            if (v->class != FILE_CLASS || !v->archived || v->length > 8) continue;
            for (u32 n = 0; n < v->length; n++) key[n] = v->name[n];
            key[v->length] = 0;
            if (find(key, v->length * 2u, 0)) continue;
            if (free_space() < 0x100) return;
            store(key, v->length * 2u, key, 4, 0);
            delete_listed(key, v->length * 2u);
            *gone = 1;                  /* the list has moved: start again */
            break;
        }
    }
}

static const Variable *variable(const u32 *list, u32 index)
{
    return *(const Variable *const *)list[3 + index];
}

static int same_name(const u16 *a, const u16 *b, u32 length)
{
    while (length && *a == *b) a++, b++, length--;
    return !length;
}

/* EVOKER puts its own files back after Python has taken them. They have no entry on
 * purpose, or Python would take them again before the next restart. */
static int is_ours(const u16 *name, u32 length)
{
    u16 key[FILE_NAME_MAX + 2];
    encode_name("EVOSETUP", key);
    if (length == 8 && same_name(name, key, 8)) return 1;
    if (length == 4 && same_name(name, key, 3)) return 1;       /* EVOA to EVOZ */
    encode_name("PY2RAM", key);
    return length == 6 && same_name(name, key, 6);
}

/* The next archive file, from `*end` down, that computers cannot see: the OS only
 * makes entries for files that it stores itself, and for all of them at a restart. */
static const Record *hidden_file(u32 *end)
{
    const u32 *list = variables();
    for (const Record *r; list && (r = next_record(end)) != 0;) {
        u32 length = r->name_bytes / 2, i = 0;
        const u32 *data = (const u32 *)(*end + r->inner);
        if (r->status != ARCHIVE_ACTIVE || r->class != FILE_CLASS || !length || length > FILE_NAME_MAX ||
            r->length <= r->inner || ((u32)data & 3) || is_ours(r->name, length)) continue;
        /* The OS reads lengths from byte 8 on, and crashes if they are too large. */
        u32 size = r->length - r->inner;
        if (size > 8 && (size < 16 || data[2] || data[3])) continue;
        for (; i < list[0]; i++) {
            const Variable *v = variable(list, i);
            if (v->class == FILE_CLASS && v->length == length && same_name(v->name, r->name, length)) break;
        }
        if (i == list[0]) return r;
    }
    return 0;
}

/* Put new files on the OS's list, the way the OS does it. Every allocation can move the
 * heap, so no app may be running, and nothing in it is kept across one. */
static void list_new_files(void)
{
    typedef u32 (*alloc_fn)(u32, u32);
    u32 end = ARCHIVE_END, methods = 0;
    const u32 *known = variables();
    for (u32 i = 0; known && i < known[0] && !methods; i++)
        if (variable(known, i)->class == FILE_CLASS) methods = variable(known, i)->methods;
    if (!methods) return;
    for (const Record *r; (r = hidden_file(&end)) != 0;) {
        u32 length = r->name_bytes / 2, *list = variables();
        if (list[0] + 2 >= list[2]) {
            u32 larger = ((alloc_fn)fw(FW_ALLOC))(LIST_TYPE, list[1] + 40), old = *(u32 *)VARIABLES;
            if (!larger) return;
            u32 *to = *(u32 **)larger;
            list = variables();
            for (u32 i = 0; i < list[0] + 3; i++) to[i] = list[i];
            to[1] += 40;
            to[2] += 10;
            *(u32 *)VARIABLES = larger;
            /* What is below a freed block moves up. Above the resident, leave it until
             * the next restart. */
            if (*(u32 *)old < (u32)resident_base()) ((void (*)(u32))fw(FW_FREE))(old);
        }
        u32 size = sizeof(Variable) + 2 * (length + 1);
        u32 handle = ((alloc_fn)fw(FW_ALLOC))(ENTRY_TYPE, size);
        if (!handle) return;
        Variable *v = *(Variable **)handle;
        for (u32 i = 0; i < size; i++) ((u8 *)v)[i] = 0;
        v->class = v->class2 = FILE_CLASS;
        v->archived = v->one = 1;
        v->length = (u8)length;
        v->methods = methods;
        for (u32 i = 0; i < length; i++) v->name[i] = r->name[i];
        list = variables();
        for (u32 i = list[0]; i; i--) list[3 + i] = list[2 + i];
        list[3] = handle;
        list[0]++;
    }
}

/* Archive bytes in use by nothing: free space, and what a collection gives back. */
static u32 archive_state(u32 *dead)
{
    u32 low = ARCHIVE_END;
    *dead = 0;
    for (const Record *r; (r = next_record(&low)) != 0;)
        if (r->status != ARCHIVE_ACTIVE) *dead += r->length + sizeof(Record);
    return low - ARCHIVE_BASE;
}

__attribute__((used)) u32 archive_free(void)
{
    u32 dead, space = archive_state(&dead);
    return space + dead > ARCHIVE_SPARE ? space + dead - ARCHIVE_SPARE : 0;
}

/* Replaced files leave dead records behind, and file_write must not collect
 * them while the app runs in place. Do it here, once the app has returned and
 * nothing points into the archive any more. */
static void reclaim_archive(void)
{
    u32 dead, space = archive_state(&dead);
    volatile u32 *failed = (volatile u32 *)(resident_base() + ROOM_WANTED_OFF);
    u32 wanted = *failed;
    u16 key[FILE_NAME_MAX + 2];
    *failed = 0;
    /* A file that did not fit is worth a collection if it fits afterwards. */
    if (!(wanted && space + dead >= wanted + ARCHIVE_SPARE + 0x100) &&
        (space >= RECLAIM_BELOW || dead < RECLAIM_WORTH)) return;
    if (space < 0x100 || !unused_name(key)) return;
    AppAPI *api = api_table();
    api->clear(0);
    api->draw_text_center(160, 104, "MAKING ROOM IN THE ARCHIVE", 0xFFFF, 1);
    api->draw_text_center(160, 124, "DO NOT TURN OFF", 0x8410, 1);
    api->present();
    /* Retiring a record is the way to ask the OS to collect. */
    store(key, 10, key, 4, 0);
    retire(key, 10, 1);
}

/* The next app down, or 0. */
static const Package *next_app(u32 *end, const Record **record)
{
    for (const Record *r; (r = next_record(end)) != 0;) {
        const Package *p = (const Package *)(*end + r->inner);
        if (r->status == ARCHIVE_ACTIVE && r->class == FILE_CLASS && !(r->inner & 3) &&
            r->length > r->inner + PACKAGE_HEADER && p->magic == PACKAGE_MAGIC &&
            p->size <= r->length - r->inner - PACKAGE_HEADER) {
            if (record) *record = r;
            return p;
        }
    }
    return 0;
}

static int before(const u32 *a, const u32 *b)
{
    const u8 *x = (const u8 *)a, *y = (const u8 *)b;
    while (*x && *x == *y) x++, y++;
    return *x < *y;
}

/* Fill the launcher's list from the archive, sorted by title. */
__attribute__((used)) void app_scan(void)
{
    u32 *list = (u32 *)(resident_base() + CATALOG_OFF), count = 0, end = ARCHIVE_END;
    const Package *p;
    while (count < CATALOG_CAPACITY && (p = next_app(&end, 0)) != 0) {
        u32 *entry = list + count++ * CATALOG_WORDS;
        for (; entry != list && before(p->catalog, entry - CATALOG_WORDS); entry -= CATALOG_WORDS)
            for (u32 i = 0; i < CATALOG_WORDS; i++) entry[i] = entry[i - CATALOG_WORDS];
        for (u32 i = 0; i < CATALOG_PACKAGE; i++) entry[i] = p->catalog[i];
        entry[CATALOG_PACKAGE] = (u32)p;
    }
    api_table()->app_count = count;
}

static int run_image(const AppImage *h)
{
    const u32 *src = (const u32 *)((const u8 *)h + EVXA_HEADER_SIZE);
    u32 text = (u32)src;
    u32 need = h->data_size + h->bss_size + h->heap_min + h->stack_size + 16;
    u32 room = HEAP[HEAP_DOWN_START] - HEAP[HEAP_MAIN_END];
    u32 size = room > HEAP_RESERVE ? (room - HEAP_RESERVE) & ~7u : 0;
    u32 handle = 0;
    if (room < 0x180000u && size >= need)
        handle = ((u32 (*)(u32, u32))fw(FW_ALLOC))(ARENA_TYPE, size);
    if (!handle) {
        show_error("NEEDS MORE FREE RAM. ARCHIVE SOME VARIABLES");
        return 0;
    }
    u32 block = ((u32 (*)(u32))fw(FW_RESOLVE))(handle);
    u32 ram = (block + 7) & ~7u, top = (block + size) & ~7u;

    src += h->text_size / 4;
    u32 *dst = (u32 *)ram, *end = dst + h->data_size / 4;
    while (dst != end) *dst++ = *src++;
    end = dst + h->bss_size / 4;
    while (dst != end) *dst++ = 0;

    const char *error = "APP FILE IS DAMAGED";
    int result = 0;
    u32 i, limit = h->data_size;
    for (i = 0; i < h->reloc_count; i++) {
        u32 off = src[i];
        if ((off & 3) || off >= limit) break;
        u32 *word = (u32 *)(ram + off);
        *word = relocate(*word, text, ram);
    }
    if (i == h->reloc_count) {
        volatile u32 *guard = (volatile u32 *)(top - h->stack_size);
        u32 regs[6];
        regs[0] = (text + h->entry) | 1;
        regs[1] = ram + h->got;
        regs[2] = (u32)api_table();
        regs[3] = ram;
        regs[4] = (u32)dst;
        regs[5] = (u32)guard;
        *guard = STACK_GUARD;
        __asm__ volatile("dsb\n isb" ::: "memory");
        result = app_enter(top, regs);
        error = *guard == STACK_GUARD ? 0 : "APP USED TOO MUCH STACK";
    }
    ((void (*)(u32))fw(FW_FREE))(handle);
    if (error) show_error(error);
    return result;
}

/* Wait until the keys are up, so that the launcher does not see the press that
 * ended the app. */
static void settle_keys(void)
{
    AppAPI *api = api_table();
    for (u32 quiet = 0, i = 0; quiet < 3 && i < 200; i++) {
        u32 down = 0;
        for (u16 key = 1; key <= 64; key++) down |= (u32)api->key_down(key);
        quiet = down ? 0 : quiet + 1;
        for (u32 n = 0; n < 16 && api->poll_key(); n++) { }
        api->delay_ms(10);
    }
}

/* Nothing runs from the archive now, so clean up after new, deleted and replaced files. */
static void clean_up(u32 released, void (*release)(void), void (*restore)(void))
{
    u32 end = ARCHIVE_END;
    if (*(volatile u32 *)(resident_base() + FILES_GONE_OFF) || hidden_file(&end)) {
        if (!released) release();       /* the back buffer would move, too */
        forget_deleted_files();
        list_new_files();
        released = 1;
    }
    if (released) restore();
    reclaim_archive();
    app_scan();                         /* apps may have moved or changed */
    settle_keys();
}

/* Run one entry of the launcher's list, or with index -1 only clean up, after the
 * launcher has deleted files. The hooks give the back buffer away
 * and get a new one; without it, api->fb is the OS surface. */
__attribute__((used)) int app_run(u32 index, void (*release)(void), void (*restore)(void))
{
    u8 *base = resident_base();
    volatile u32 *active = (volatile u32 *)(base + APP_ACTIVE_OFF);
    if (*active) return 0;
    if (index == ~0u) {
        clean_up(0, release, restore);
        return 0;
    }
    if (index >= api_table()->app_count) return 0;
    const Package *p = (const Package *)
        ((const u32 *)(base + CATALOG_OFF))[index * CATALOG_WORDS + CATALOG_PACKAGE];
    if (p->magic != PACKAGE_MAGIC) return 0;
    if (p->version != PACKAGE_VERSION) {
        show_error("MADE FOR ANOTHER EVOKER. BUILD IT AGAIN");
        return 0;
    }
    if (!valid(&p->image, p->size)) {
        show_error("APP FILE IS DAMAGED");
        return 0;
    }
    u32 direct = p->image.flags & FLAG_DIRECT_SCREEN;
    *active = 1;
    if (direct) release();
    api_table()->clear(0xFFFF);
    int result = run_image(&p->image);
    clean_up(direct, release, restore);
    *active = 0;
    return result;
}

/* The largest file that fits without collecting garbage. */
__attribute__((used)) u32 api_file_space(void)
{
    u32 space = free_space(), kept = ARCHIVE_SPARE + sizeof(Record) + FILE_PREFIX + FILE_HEADER;
    if (space <= kept) return 0;
    space = (space - kept) & ~3u;
    return space < FILE_SIZE_MAX - FILE_HEADER ? space : FILE_SIZE_MAX - FILE_HEADER;
}

/* Never collects garbage: that would move the running app and its files. */
__attribute__((used)) int api_file_write(const char *name, const void *data, u32 size)
{
    u16 key[FILE_NAME_MAX + 2];
    u32 bytes = encode_name(name, key);
    if (!bytes || !size || size > FILE_SIZE_MAX - FILE_HEADER) return -1;
    int exists = find(key, bytes, 0) != 0;
    if (size > api_file_space()) {
        *(volatile u32 *)(resident_base() + ROOM_WANTED_OFF) = size;
        return -2;
    }
    if (exists) retire(key, bytes, 0);
    store(key, bytes, data, size, FILE_HEADER);
    return 0;
}

/* Skips files whose names have characters that encode_name does not write. */
__attribute__((used)) const void *api_file_next(u32 *cursor, char *name, u32 *size)
{
    u32 end = *cursor ? *cursor : ARCHIVE_END;
    for (const Record *r; (r = next_record(&end)) != 0;) {
        u32 n = 0, count = r->name_bytes / 2;
        *cursor = end;
        if (r->status != ARCHIVE_ACTIVE || r->class != FILE_CLASS || r->length <= r->inner ||
            !count || count > FILE_NAME_MAX) continue;
        for (; n < count; n++) {
            u32 c = r->name[n];
            if (c - 0xE800u < 26u) name[n] = (char)(c - 0xE800u + 'A');
            else if (n && c - 0xE401u < 10u) name[n] = (char)(c - 0xE401u + '0');
            else break;
        }
        if (n < count) continue;
        name[n] = 0;
        u32 length = r->length - r->inner;
        const u8 *data = contents((const u8 *)end + r->inner, &length);
        if (size) *size = length;
        return data;
    }
    return 0;
}

/* These files start with a tag. Leave other files with such names alone. */
static void remove_file(const char *name, u32 tag)
{
    u16 key[FILE_NAME_MAX + 2];
    u32 bytes = encode_name(name, key), size;
    const u8 *data = find(key, bytes, &size);
    if (data && size > 4 && !((u32)data & 3) && *(const u32 *)data == tag) delete_listed(key, bytes);
}

/* Uninstall: delete every app, EVOKER's settings, and the files that Doom keeps. */
__attribute__((used)) void app_remove_all(void)
{
    char name[8];
    const Record *r;
    for (u32 end = ARCHIVE_END; next_app(&end, &r);) {
        u16 key[9];
        u32 n = r->name_bytes > 16 ? 16 : r->name_bytes;
        for (u32 i = 0; i < n / 2; i++) key[i] = r->name[i];
        key[n / 2] = 0;
        delete_listed(key, n);
        end = ARCHIVE_END;
    }
    remove_file("EVOKERCF", 0x434B5645u);       /* EVKC, launcher.c */
    name[0] = 'D'; name[1] = name[2] = 'O'; name[3] = 'M'; name[5] = 0;
    for (name[4] = 'A'; name[4] <= 'H'; name[4]++) remove_file(name, 0x31445745u);   /* EWD1 */
    name[4] = 'S'; name[6] = 0;
    for (name[5] = '0'; name[5] <= '5'; name[5]++) remove_file(name, 0x31535645u);   /* EVS1 */
}
