/* Host tests for evoker/launcher/launcher.c with a small fake archive.
 * With arguments (.evapp files, or NAME=SIZE[:MAGIC[:TITLE]] for other files) it saves screenshots
 * of the launcher showing those files to the directory in $SHOTS. */
#define _GNU_SOURCE
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "evo_api.h"

static u32 archive_free(void);
#define ARCHIVE_FREE archive_free
#include "../../evoker/launcher/launcher.c"

typedef struct { char name[9]; u8 *data; u32 size; int gone; } Entry;
static Entry archive[80];
static int entries, launched, cleaned, uninstalled, checks, fails;
static u8 *memory;                      /* below 4 GB, as the launcher keeps addresses in 32 bits */
static u32 memory_used, clock_ms, hour = 15, now = 7;
static const u8 *keys;
static u16 down;
static u32 down_until;
static jmp_buf done;
static u8 font[760], spacing[95];
static char shown[4096];                /* all text of the last frame */

#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

static u8 *add(const char *name, const void *data, u32 size)
{
    Entry *e = &archive[entries++];
    memset(e, 0, sizeof *e);
    strcpy(e->name, name);
    e->data = memory + memory_used;
    e->size = size;
    memory_used += (size + 7) & ~7u;
    memset(e->data, 0, size);
    if (data) memcpy(e->data, data, size);
    return e->data;
}

static void add_app(const char *name, const char *title, const char *prefix)
{
    u8 *p = add(name, 0, 700);
    App *a = (App *)(p + 12);
    memcpy(p, "EVAP", 4);
    strcpy(a->title, title);
    strcpy(a->desc, "Short description");
    a->scale = 2;
    memcpy(a->files, prefix, strlen(prefix));
}

static Entry *entry(const char *name)
{
    for (int i = 0; i < entries; i++)
        if (!archive[i].gone && !strcmp(archive[i].name, name)) return &archive[i];
    return 0;
}

static void scan(void)
{
    App *list = (App *)((u8 *)api - 0xF00 + 0x2580);
    int count = 0;
    for (int i = 0; i < entries; i++) {
        if (archive[i].gone || memcmp(archive[i].data, "EVAP", 4)) continue;
        App a = *(App *)(archive[i].data + 12);
        a.package = (u32)(unsigned long)archive[i].data;
        int at = count++;
        for (; at && strcmp(a.title, list[at - 1].title) < 0; at--) list[at] = list[at - 1];
        list[at] = a;
    }
    api->app_count = (u32)count;
}

static u32 archive_free(void)
{
    u32 used = 0;
    for (int i = 0; i < entries; i++) if (!archive[i].gone) used += archive[i].size + 44;
    return 0x2F0000 - used;
}

static const void *file_next(u32 *cursor, char *name, u32 *size)
{
    for (u32 i = *cursor; i < (u32)entries; i++) {
        if (archive[i].gone) continue;
        *cursor = i + 1;
        strcpy(name, archive[i].name);
        *size = archive[i].size;
        return archive[i].data;
    }
    return 0;
}

static const void *file_find(const char *name, u32 *size)
{
    Entry *e = entry(name);
    if (size) *size = e ? e->size : 0;
    return e ? e->data : 0;
}

static int file_delete(const char *name)
{
    Entry *e = entry(name);
    if (!e) return -1;
    e->gone = 1;
    return 0;
}

static int archive_full;
static int file_write(const char *name, const void *data, u32 size)
{
    if (archive_full) return -2;
    file_delete(name);
    add(name, data, size);
    return 0;
}

static int run_app(int index)
{
    if (index == -1) cleaned++, archive_full = 0, scan();
    else launched = index;
    return 0;
}

static void remove_all(void) { uninstalled = 1; }

static void fill_rect(int x, int y, int w, int h, u16 color) { fb_fill(api, x, y, w, h, color); }

static u32 text_width(const char *s, int scale)
{
    u32 w = 0;
    for (; *s; s++) w += spacing[*s - 32];
    return w * (u32)scale;
}

static void draw_text(int x, int y, const char *s, u16 color, int scale)
{
    CHECK(x >= 0 && y >= 0 && x + (int)text_width(s, scale) <= 320 + scale && y + 8 * scale <= 240);
    strcat(strcat(shown, s), "|");
    for (; *s; x += spacing[*s++ - 32] * scale)
        for (int row = 0; row < 8; row++)
            for (int bit = 0; bit < 8; bit++)
                if (font[(*s - 32) * 8 + row] >> (7 - bit) & 1)
                    fb_fill(api, x + bit * scale, y + row * scale, scale, scale, color);
}

static void draw_text_center(int x, int y, const char *s, u16 color, int scale)
{
    draw_text(x - (int)text_width(s, scale) / 2, y, s, color, scale);
}

static void draw_sprite(int x, int y, int w, int h, const u16 *p, int clear)
{
    for (int row = 0; row < h; row++)
        for (int column = 0; column < w; column++, p++)
            if (*p != clear) fb_pixel(api, x + column, y + row, *p);
}

static void clear(u16 color) { fill_rect(0, 0, 320, 240, color); }
static void present(void) { }
static u32 ticks(void) { return clock_ms; }
static void delay_ms(u32 ms) { clock_ms += ms; }
static void get_time(u32 *h, u32 *m) { *h = hour; *m = now; }
static int set_time(u32 h, u32 m)
{
    CHECK(h < 24 && m < 60);
    hour = h;
    now = m;
    return 0;
}

/* Keys come from a script. HOLD keeps the next key down for a second, and TICK
 * lets a minute pass. */
enum { END, HOLD = 100, TICK };
static u16 poll_key(void)
{
    if (clock_ms < down_until) { shown[0] = 0; return 0; }
    if (*keys == END) longjmp(done, 1);
    shown[0] = 0;
    if (*keys == TICK) { keys++; now++; return 0; }
    if (*keys == HOLD) { down = keys[1]; down_until = clock_ms + 1000; keys++; }
    return *keys++;
}
static u16 wait_key(void) { return poll_key(); }
static int key_down(u16 key) { return key == down && clock_ms < down_until; }

/* Run the launcher until the keys are used up. Returns 1 if it exits by itself. */
#define PRESS(...) press((const u8[]){ __VA_ARGS__, END })
static int press(const u8 *script)
{
    keys = script;
    launched = -1;
    shown[0] = 0;
    if (setjmp(done)) return 0;
    app_main(api);
    return 1;
}

static void fresh(void)
{
    entries = cleaned = 0;
    memory_used = 0;
    memset(selected, 0, sizeof selected);
    memset(top, 0, sizeof top);
    add("EVOSETUP", "text", 4);
    add("PY2RAM", "text", 4);
    add("EVOA", "text", 4);
}
#define SEES(text) (strstr(shown, text) != 0)

static void save(const char *name)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s.ppm", getenv("SHOTS"), name);
    FILE *f = fopen(path, "wb");
    if (!f) exit(2);
    fprintf(f, "P6 320 240 255\n");
    for (int i = 0; i < 320 * 240; i++) {
        u16 p = api->fb[i];
        putc((p >> 11) * 255 / 31, f);
        putc((p >> 5 & 63) * 255 / 63, f);
        putc((p & 31) * 255 / 31, f);
    }
    fclose(f);
}

static void screenshots(int argc, char **argv)
{
    static const u8 PYTHON_FILE[] = "\x13\1\0\0\x9A\2\0\0\5\0\0\0HELLO\0\3\1\0\2";
    static u8 buffer[1 << 20];
    char name[16];
    fresh();
    for (int i = 1; i < argc; i++) {
        char *end = strchr(argv[i], '=');
        if (end) {
            snprintf(name, sizeof name, "%.*s", (int)(end - argv[i]), argv[i]);
            u32 size = (u32)atoi(end + 1);
            add(name, size < 4000 ? PYTHON_FILE : 0, size < 4000 ? sizeof PYTHON_FILE : size);
            archive[entries - 1].size = size;
            char *magic = strchr(end, ':');
            if (magic) {
                memcpy(archive[entries - 1].data, magic + 1, 4);
                if (magic[5]) strcpy((char *)archive[entries - 1].data + (magic[2] == 'G' ? ROM_TITLE : 4), magic + 6);
            }
            continue;
        }
        FILE *f = fopen(argv[i], "rb");
        if (!f) exit(2);
        u32 size = (u32)fread(buffer, 1, sizeof buffer, f);
        fclose(f);
        snprintf(name, sizeof name, "APP%d", i);
        add(name, buffer, size);
    }
    scan();
    PRESS(K_DOWN, K_UP); save("00-no-clock");
    time_set = 1;
    PRESS(K_DOWN, K_UP); save("01-apps");
    PRESS(K_DOWN, K_DOWN, K_DOWN, K_DOWN); save("02-doom");
    PRESS(K_DEL); save("03-delete");
    PRESS(K_RIGHT); save("04-end");
    PRESS(K_F2, K_UP); save("05-files");
    PRESS(K_F2, K_DOWN, K_DOWN, K_DOWN, K_DOWN); save("05a-files-game");
    PRESS(K_F2, K_RIGHT, K_DOWN); save("06-python");
    PRESS(K_F2, K_LEFT, K_LEFT);
    PRESS(K_F2, K_DEL); save("07-delete-file");
    PRESS(K_F3, K_UP); save("08-setup");
    PRESS(K_F3, K_DOWN); save("09-clock");
    PRESS(K_F3, K_DOWN); save("10-set-time");
    PRESS(K_F3, K_DOWN); save("10a-about");
    PRESS(K_F3, K_DOWN); save("11-uninstall");
    PRESS(K_F3, K_ENTER); save("12-uninstall-ask");
    PRESS(K_F3, K_UP, K_UP, K_UP, K_UP);
    for (int i = 1; i < THEME_COUNT; i++) {
        PRESS(K_F3, K_RIGHT, K_F1, K_LEFT);
        snprintf(name, sizeof name, "13-theme%d", i);
        save(name);
    }
    fresh();
    scan();
    PRESS(K_UP); save("14-empty");
}

int main(int argc, char **argv)
{
    memory = mmap(0, 1 << 25, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
    if (memory == MAP_FAILED) return 2;
    api = (AppAPI *)(memory + 0xF00);
    memory += 0x8000;
    FILE *f = fopen("api/font_ce.bin", "rb");
    if (!f || fread(font, 1, sizeof font, f) != sizeof font) return 2;
    fclose(f);
    f = fopen("api/font_ce_spacing.bin", "rb");
    if (!f || fread(spacing, 1, sizeof spacing, f) != sizeof spacing) return 2;
    fclose(f);
    static u16 screen[320 * 240];
    api->fb = screen; api->clear = clear; api->fill_rect = fill_rect; api->draw_text = draw_text;
    api->draw_text_center = draw_text_center; api->text_width = text_width; api->draw_sprite = draw_sprite;
    api->present = present; api->ticks = ticks; api->delay_ms = delay_ms; api->get_time = get_time; api->set_time = set_time;
    api->poll_key = poll_key; api->wait_key = wait_key; api->key_down = key_down; api->run_app = run_app;
    api->uninstall = remove_all; api->file_next = file_next; api->file_find = file_find;
    api->file_delete = file_delete; api->file_write = file_write;
    if (argc > 1) {
        screenshots(argc, argv);
        return 0;
    }

    /* The list: run, move, page and jump with a letter key (O is 36, S is 43). */
    fresh();
    add_app("A1", "ALPHA", ""); add_app("A2", "ONE", "ONE"); add_app("A3", "OTHER", "");
    add_app("A4", "SNAKE", ""); add("ONE1", 0, 5000); add("ONESAVE", 0, 100); add("NOTES", 0, 2000);
    scan();
    PRESS(K_DOWN, K_ENTER);
    CHECK(launched == 1 && SEES("Data|5.0 KB"));
    CHECK(PRESS(K_CLEAR) == 1);
    PRESS(36); CHECK(selected[APPS] == 2);
    PRESS(36); CHECK(selected[APPS] == 1);
    PRESS(43); CHECK(selected[APPS] == 3);
    PRESS(26); CHECK(selected[APPS] == 3);
    PRESS(K_RIGHT, K_DOWN); CHECK(selected[APPS] == 3);
    PRESS(K_LEFT, K_UP); CHECK(selected[APPS] == 0);
    PRESS(HOLD, K_DOWN); CHECK(selected[APPS] == 3);

    /* Deleting asks first, and takes the app's data files along and nothing else. */
    PRESS(36, 36, K_DEL); CHECK(SEES("DELETE APP?") && SEES("OTHER||Frees") && selected[APPS] == 2);
    PRESS(36, K_DEL); CHECK(SEES("ONE and 2 data"));
    PRESS(K_DEL, K_CLEAR); CHECK(selected[APPS] == 1 && entry("A2") && !cleaned && SEES("Run"));
    PRESS(K_DEL, K_DOWN, K_DEL, K_ENTER);
    CHECK(!entry("A2") && !entry("ONE1") && !entry("ONESAVE") && cleaned == 1);
    CHECK(entry("NOTES") && entry("A3") && entry("EVOSETUP") && api->app_count == 3 && SEES("OTHER"));
    PRESS(K_DEL, K_ENTER); PRESS(K_DEL, K_ENTER); PRESS(K_DEL, K_ENTER);
    CHECK(!api->app_count && entry("NOTES") && SEES("NO APPS"));
    PRESS(K_DEL, K_ENTER, K_ENTER, K_RIGHT, K_DOWN, 36); CHECK(cleaned == 4 && launched == -1);

    /* Other files: sorted, without EVOKER's own. */
    fresh(); add("ZED", 0, 10); add("NOTES", 0, 2000); add_app("A1", "ONE", "NO"); add("BIG", 0, 3 << 20); scan();
    PRESS(K_F2);
    CHECK(file_count == 3 && !strcmp(files[0].name, "BIG") && !strcmp(files[2].name, "ZED"));
    CHECK(SEES("3.0 MB") && SEES("ZED") && !SEES("EVOSETUP") && !SEES("PY2RAM") && !SEES("EVOA"));
    PRESS(K_F2, K_DOWN); CHECK(SEES("USED BY|ONE"));
    PRESS(K_F2, K_DEL); CHECK(SEES("ONE uses it."));
    PRESS(K_F2, K_DEL, K_ENTER);
    CHECK(!entry("NOTES") && entry("A1") && entry("BIG") && cleaned == 1 && file_count == 2);

    /* A user's programs, and files of an app with a longer prefix, are not an app's data. */
    fresh(); add_app("A1", "ONE", "ONE"); add_app("A2", "TWO", "ONEB");
    add("ONENOTE", "\x13\1\0\0\x9A\2\0\0\7\0\0\0ONENOTE\0\3\1\0\2", 24); add("ONEVAR", "\x13\1\0\0\5\0\0\0\6\0\0\0ONEVAR\0hello", 24);
    add("ONEBSAVE", 0, 50); add("ONE1", 0, 50); scan();
    PRESS(K_DEL, K_ENTER);
    CHECK(!entry("A1") && !entry("ONE1") && entry("ONENOTE") && entry("ONEVAR") && entry("ONEBSAVE") && entry("A2"));

    fresh(); add_app("A1", "ONE", "SAME"); add_app("A2", "TWO", "SAME"); add("SAME1", 0, 50); scan();
    PRESS(K_DEL, K_ENTER); CHECK(!entry("A1") && entry("SAME1"));

    /* Left and right move by whole pages. */
    fresh();
    for (int i = 0; i < 20; i++) add((const char[]){ 'F', (char)('A' + i), 0 }, 0, 9);
    scan();
    PRESS(K_F2, K_DOWN, K_RIGHT); CHECK(selected[FILES] == 8 && top[FILES] == 7);
    PRESS(K_F2, K_RIGHT, K_RIGHT); CHECK(selected[FILES] == 19 && top[FILES] == 13);
    PRESS(K_F2, K_LEFT, K_LEFT, K_LEFT, K_LEFT); CHECK(selected[FILES] == 0 && top[FILES] == 0);

    /* Files are grouped by type. Saves show what they belong to. */
    static u8 rom[80] = "EGB1", part[16] = "EGB2", memory_save[40] = "EGBS", doom[40] = "EVS1E1M1";
    memcpy(rom + ROM_TITLE, "POKEMON", 7);
    fresh(); add_app("A1", "GAME BOY", "GB"); add_app("A2", "DOOM", "DOOM");
    add("GBXA", rom, 80); add("GBXB", part, 16); add("GBXS", memory_save, 40); add("GBQS", memory_save, 40);
    add("DOOMS0", doom, 40); add("AAA", 0, 9); add("HI", "\x13\1\0\0\x9A\2\0\0\2\0\0\0HI\0\3\1\0\2", 19); scan();
    PRESS(K_F2);
    CHECK(SEES("SAVES|DOOMS0|GBQS|GBXS|GAME DATA|GBXA|GBXB|") && SEES("E1M1|Saved game|"));
    PRESS(K_F2, K_DOWN); CHECK(SEES("Saved game|USED BY|GAME BOY"));
    PRESS(K_F2, K_DOWN, K_DEL); CHECK(SEES("GBXS|Saved game|POKEMON|") && !SEES("uses it"));
    PRESS(K_F2, K_DOWN, K_DOWN); CHECK(SEES("POKEMON|Game Boy ROM|"));
    PRESS(K_F2, K_DOWN, K_DOWN); CHECK(SEES("OTHER|AAA|PYTHON|HI|") && SEES("Python|program|"));
    PRESS(K_F1, K_DOWN, K_DEL); CHECK(SEES("Includes"));
    /* Every file is on some page, in both directions. */
    for (int back = 0; back < 2; back++) {
        int seen[7] = { 0 };
        if (!back) selected[FILES] = top[FILES] = 0;
        PRESS(K_F2);
        for (int turn = 0; turn < 7; turn++) {
            for (int i = 0; i < 7; i++) { char row[12]; snprintf(row, sizeof row, "|%s|", files[i].name); seen[i] |= SEES(row); }
            if (back) PRESS(K_F2, K_LEFT); else PRESS(K_F2, K_RIGHT);
        }
        for (int i = 0; i < 7; i++) CHECK(seen[i]);
        CHECK(selected[FILES] == (back ? 0 : 6));
    }

    /* Damaged titles stay inside their field. */
    fresh(); add_app("A1", "", ""); memset(entry("A1")->data + 12, 'W', 57); scan();
    PRESS(K_DEL); CHECK(SEES("WWWWWWWWWWWWWWW"));

    /* Settings are stored when they change, and are not listed. */
    fresh(); add("NOTES", 0, 90); scan(); archive_full = 1;
    PRESS(K_F3, K_RIGHT, K_DOWN, K_RIGHT, K_F2);
    CHECK(cleaned == 1 && entry("EVOKERCF") && file_count == 1 && options.theme == 1);
    PRESS(K_F3, K_DOWN, K_DOWN);
    char about[sizeof shown];
    int n = 0;
    for (const char *p = shown; *p; p++) if (*p != '|') about[n++] = *p;
    about[n] = 0;
    CHECK(strstr(about, "EVOKER" EVOKER_VERSION "BYAdam Hassan@adamkadaban"));
    if (text_width(EVOKER_VERSION, 1) > PANE_W) CHECK(!SEES(EVOKER_VERSION));
    selected[SETUP] = CLOCK;
    PRESS(K_F3, K_DOWN); CHECK(SEES("15:07"));
    selected[SETUP] = CLOCK;
    int used = entries;
    PRESS(K_MODE, K_RIGHT, K_LEFT, K_CLEAR);
    CHECK(entries == used && options.theme == 1 && options.clock24);
    entry("EVOKERCF")->data[4] = 99;
    options.theme = 5;
    PRESS(TICK); CHECK(options.theme == 0 && !SEES("3:08 PM"));
    time_set = 1;
    PRESS(K_UP); CHECK(SEES("3:08 PM"));
    hour = 0; now = 5;
    PRESS(TICK); CHECK(SEES("12:06 AM"));
    now = 59; selected[SETUP] = SET_TIME;
    PRESS(K_F3, K_LEFT, 11, 11); CHECK(hour == 23 && now == 1 && SEES("11:01 PM"));
    PRESS(K_F3, K_RIGHT, 12, 12, 10, K_ENTER); CHECK(hour == 0 && now == 59);
    selected[SETUP] = THEME;
    PRESS(K_F3, K_ADD, K_SUB); CHECK(hour == 0 && now == 59 && !options.theme);

    /* Uninstall. */
    entry("EVOKERCF")->data[0] = 'x';
    PRESS(K_F3, K_UP, K_RIGHT, K_CLEAR); CHECK(entry("EVOKERCF")->data[0] == 'x');
    PRESS(K_F3, K_DOWN, K_DOWN, K_DOWN, K_DOWN, K_ENTER, K_ENTER, K_CLEAR); CHECK(!uninstalled);
    CHECK(PRESS(K_F3, K_ENTER, K_DEL, K_DOWN, K_CLEAR) == 1 && uninstalled);
    fresh();
    add_app("A1", "ONE", "ONE"); add_app("A2", "TWO", "TWO"); add("ONE1", 0, 50); add("TWOSAVE", 0, 50);
    add("NOTES", 0, 50); scan();
    selected[SETUP] = UNINSTALL;
    PRESS(K_F3, K_ENTER, K_DEL, K_CLEAR);
    CHECK(uninstalled && !entry("ONE1") && !entry("TWOSAVE") && entry("NOTES") && entry("EVOSETUP"));

    printf("launcher: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
