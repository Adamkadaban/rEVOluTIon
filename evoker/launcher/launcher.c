/* EVOKER's app list, file manager and settings. */
#include "evo_api.h"
#include "evo_lib.h"

#ifndef EVOKER_VERSION
#define EVOKER_VERSION "unknown"
#endif

/* Fixed resident offsets (kept in sync with evoker/tools/evopack.py). */
#define LAYOUT_API_TABLE_OFF 0xF00
#define LAYOUT_APP_LOADER_OFF 0x1100
#define LAYOUT_CATALOG_OFF 0x2580
#define LAYOUT_CATALOG_ENTRY_SIZE 72
#define LAYOUT_MAX_APPS 32

typedef struct {
    char title[16];
    char desc[40];
    u8 scale;
    char files[8];              /* start of the names of the app's data files, or empty */
    u8 pad[3];
    u32 package;                /* address in the archive, set by app_loader.c */
} App;
typedef char app_size_check[sizeof(App) == LAYOUT_CATALOG_ENTRY_SIZE ? 1 : -1];

#define PACKAGE_MAGIC 0x50415645u       /* "EVAP" */
#define PACKAGE_ICON 84                 /* 16x16 RGB565 */
#define ICON_CLEAR 0xF81F

#define OPTIONS_FILE "EVOKERCF"
#define OPTIONS_MAGIC 0x434B5645u       /* "EVKC", also in app_loader.c */

enum {
    BAR_H = 24, TABS_Y = 224,
    ROW_H = 25, VISIBLE = 8, GROUP_H = 15,
    LIST_W = 204, PANE_X = LIST_W + 9, PANE_W = 320 - PANE_X - 7,
    REPEAT_DELAY_MS = 400, REPEAT_MS = 80,
    MAX_FILES = 64,
};
enum { ROM_TITLE = 32 };                 /* in the first ROM file, see apps/gameboy/src/app.h */
enum { APPS, FILES, SETUP, TABS };
enum { THEME, CLOCK, SET_TIME, ABOUT, UNINSTALL, SETTINGS };
enum { SAVE, GAME, APP_DATA, PYTHON, APPVAR };     /* groups in FILES, in this order */

#define RGB(c) (u16)(((c) >> 8 & 0xF800) | ((c) >> 5 & 0x07E0) | ((c) >> 3 & 0x001F))
#define WARN RGB(0xC62F2F)

typedef struct {
    char name[8];
    u16 bar, bar_text, page, text, muted, pane, rule, select, accent, key;
} Theme;

static const Theme THEMES[] = {
    { "EMBER", RGB(0x0D0506), 0xFFFF, RGB(0x1C0E0B), RGB(0xE8D6C8), RGB(0xA8968C),
      RGB(0x2A1712), RGB(0x4A2A1E), RGB(0xC4501A), RGB(0xED782B), RGB(0xED782B) },
    { "OCEAN", RGB(0x06121F), 0xFFFF, RGB(0x0B1F33), RGB(0xDBE9F5), RGB(0x8FA9C0),
      RGB(0x12304C), RGB(0x1F466B), RGB(0x1F78C8), RGB(0x5FC3FF), RGB(0x5FC3FF) },
    { "FOREST", RGB(0x07140C), 0xFFFF, RGB(0x0E2417), RGB(0xDCEBDD), RGB(0x93AC97),
      RGB(0x16361F), RGB(0x235237), RGB(0x2F8A4A), RGB(0x8FDC6A), RGB(0x8FDC6A) },
    { "PLUM", RGB(0x12091C), 0xFFFF, RGB(0x1F1130), RGB(0xEADFF5), RGB(0xA796BD),
      RGB(0x2E1B46), RGB(0x432A62), RGB(0x8145C4), RGB(0xD58BFF), RGB(0xD58BFF) },
    { "SLATE", RGB(0x0C0E11), 0xFFFF, RGB(0x16191D), RGB(0xE4E7EA), RGB(0x979EA6),
      RGB(0x20252B), RGB(0x323940), RGB(0x4A5561), RGB(0xE8B93C), RGB(0xE8B93C) },
    { "PAPER", RGB(0x2B3A4A), 0xFFFF, RGB(0xF7F5F0), RGB(0x22282E), RGB(0x555D64),
      RGB(0xEBE7DE), RGB(0xD5CFC2), RGB(0x2F6FB5), RGB(0xE0762A), RGB(0x9C4A10) },
};
enum { THEME_COUNT = sizeof THEMES / sizeof *THEMES };

typedef struct { u32 magic; u8 theme, clock24, pad[2]; } Options;
typedef struct { char name[9]; u8 kind; u32 size; const App *owner; const char *type; } File;

/* Files of the bundled apps, by their first four bytes. */
static const struct { char magic[5]; u8 kind; char type[16]; } TYPES[] = {
    { "EGBS", SAVE, "Saved game" }, { "EGBZ", SAVE, "Save state" },
    { "EVS1", SAVE, "Saved game" }, { "CEC\1", SAVE, "Saved game" },
    { "BLCK", SAVE, "High scores" }, { "2048", SAVE, "High score" }, { "NAKE", SAVE, "High score" },
    { "EGB1", GAME, "Game Boy ROM" }, { "EGB2", GAME, "Game Boy ROM" }, { "EWD1", GAME, "Doom data" },
    { "EGBC", APP_DATA, "Settings" },
};

static AppAPI *api;
static const Theme *ui;
static Options options, stored;
static int options_ours;                /* no other file has the name */
static File files[MAX_FILES];
static int file_count;
static int tab, asking;                 /* asking: the pane wants a yes or no */
static int selected[TABS], top[TABS];
static int minute;                      /* on screen */
static int time_set;                    /* the clock starts at midnight after a restart */
static u32 held, held_at;

static App *app(int index)
{
    return (App *)((u8 *)api - LAYOUT_API_TABLE_OFF + LAYOUT_CATALOG_OFF) + index;
}

/* Entry 8 of app_loader.c: free archive bytes, with those of deleted files. */
#ifndef ARCHIVE_FREE
#define ARCHIVE_FREE() ((u32 (*)(void)) \
    ((u32)api - LAYOUT_API_TABLE_OFF + LAYOUT_APP_LOADER_OFF + 4 * 8 + 1))()
#endif

static int count_of(int which)
{
    int apps = (int)api->app_count;
    return which == APPS ? (apps < LAYOUT_MAX_APPS ? apps : LAYOUT_MAX_APPS)
         : which == FILES ? file_count : SETTINGS;
}

/* Text */

static int same(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

static int before(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a < *b;
}

/* `start` has 8 characters, or fewer and a zero. An empty one matches nothing. */
static int starts_with(const char *name, const char *start)
{
    int n = 0;
    while (n < 8 && start[n] && start[n] == name[n]) n++;
    return n && (n == 8 || !start[n]);
}

static char *put(char *out, const char *text)
{
    while (*text) *out++ = *text++;
    *out = 0;
    return out;
}

static char *put_number(char *out, u32 value)
{
    char digits[12];
    return put(out, evo_itoa((s32)value, digits));
}

static char *put_size(char *out, u32 bytes)
{
    if (bytes < 1000) return put(put_number(out, bytes), " B");
    u32 tenths = (bytes * 10 + 1023) / 1024;
    const char *unit = " KB";
    if (tenths >= 10000) {
        tenths = (tenths + 1023) / 1024;
        unit = " MB";
    }
    if (tenths < 100) {
        out = put(put_number(out, tenths / 10), ".");
        return put(put_number(out, tenths % 10), unit);
    }
    return put(put_number(out, tenths / 10), unit);
}

static void text_right(int x, int y, const char *text, u16 color)
{
    api->draw_text(x - (int)api->text_width(text, 1), y, text, color, 1);
}

/* Wrap text to the pane. Returns the y below it. */
static int paragraph(int y, const char *text, u16 color)
{
    char line[40];
    int n = 0, space = 0;
    for (;; text++) {
        if (*text && *text != '\n') {
            if (*text == ' ') space = n;
            line[n++] = *text;
            line[n] = 0;
            if (n < 39 && (int)api->text_width(line, 1) <= PANE_W) continue;
            if (space) {                /* the last word goes to the next line */
                text -= n - 1 - space;
                n = space;
            } else {
                text--;
                n--;
            }
        }
        line[n] = 0;
        api->draw_text(PANE_X, y, line, color, 1);
        y += 11;
        n = space = 0;
        if (!*text) return y;
    }
}

/* Files */

static int is_app(const void *data, u32 size)
{
    return size > 4 && !((unsigned long)data & 3) && *(const u32 *)data == PACKAGE_MAGIC;
}

/* EVOKER needs these to start again after a restart. */
static int is_hidden(const char *name)
{
    return same(name, "EVOSETUP") || same(name, "PY2RAM") || same(name, OPTIONS_FILE) ||
           (starts_with(name, "EVO") && name[3] && !name[4]);
}

/* AppVars start with their type, a version, two lengths and their name. Python
 * programs have a 0 and then 1 or 2 after one more length. */
static int kind_of(const u8 *data, u32 size)
{
    if (size < 16 || data[0] != 0x13 || data[8] > 8 || data[9]) return APP_DATA;
    u32 at = 12u + data[8] + 3;
    return at + 2 <= size && !data[at] && (data[at + 1] == 1 || data[at + 1] == 2) ? PYTHON : APPVAR;
}

static void set_type(File *f, const u8 *data)
{
    f->kind = (u8)kind_of(data, f->size);
    f->type = f->kind == PYTHON ? "Python program" : f->kind == APPVAR ? "AppVar" : "App data";
    if (f->kind != APP_DATA || f->size < 4) return;
    for (u32 i = 0; i < sizeof TYPES / sizeof *TYPES; i++) {
        int n = 0;
        while (n < 4 && data[n] == (u8)TYPES[i].magic[n]) n++;
        if (n < 4) continue;
        f->kind = TYPES[i].kind;
        f->type = TYPES[i].type;
    }
}

/* What the user called it: the description of a Doom save, or the title of a Game
 * Boy game, which is in its first ROM file. Empty if there is none. */
static void file_title(const File *f, char *out)
{
    u32 size;
    const char *data = api->file_find(f->name, &size), *from = 0;
    int n = 0;
    out[0] = 0;
    if (!data || size < 4) return;
    if (starts_with(data, "EVS1") && size >= 28) {
        from = data + 4;
    } else if (starts_with(data, "EGB") && data[3] != 'C') {
        char name[9];
        char *end = put(name, f->name);
        end[-1] = 'A';
        data = api->file_find(name, &size);
        if (data && size >= ROM_TITLE + 24 && starts_with(data, "EGB1")) from = data + ROM_TITLE;
    }
    for (; from && n < 23 && from[n] >= ' ' && from[n] <= '~'; n++) out[n] = from[n];
    out[n] = 0;
}

/* The app that a data file belongs to: the one with the longest prefix that fits.
 * If two claim it, neither has it. Python programs and AppVars belong to the user,
 * whatever their name. */
static const App *owner(const char *name, const void *data, u32 size)
{
    const App *best = 0;
    int longest = 0;
    if (kind_of(data, size) != APP_DATA) return 0;
    for (int i = 0; i < count_of(APPS); i++) {
        int n = 0;
        while (n < 8 && app(i)->files[n]) n++;
        if (n < longest || !starts_with(name, app(i)->files)) continue;
        best = n == longest ? 0 : app(i);
        longest = n;
    }
    return best;
}

static void list_files(void)
{
    for (int i = 0; i < count_of(APPS); i++) {      /* never trust a file's strings */
        App *a = app(i);
        a->title[15] = a->desc[39] = 0;
        if (a->scale != 2) a->scale = 1;
    }
    char name[9];
    u32 cursor = 0, size;
    const void *data;
    file_count = 0;
    while (file_count < MAX_FILES && (data = api->file_next(&cursor, name, &size)) != 0) {
        if (is_app(data, size) || is_hidden(name)) continue;
        File f;
        put(f.name, name);
        f.size = size;
        f.owner = owner(name, data, size);
        set_type(&f, data);
        int at = file_count++;
        for (; at && (f.kind < files[at - 1].kind ||
                      (f.kind == files[at - 1].kind && before(name, files[at - 1].name))); at--)
            files[at] = files[at - 1];
        files[at] = f;
    }
}

/* Add up an app's own file and its data files, and with `remove` delete them. */
static u32 app_files(const App *a, u32 *data_size, int *data_count, int *saves, int remove)
{
    char name[9];
    u32 cursor = 0, size, own = 0;
    const void *data;
    *data_size = 0;
    *data_count = *saves = 0;
    while ((data = api->file_next(&cursor, name, &size)) != 0) {
        if ((u32)(unsigned long)data == a->package) own = size;
        else if (!is_app(data, size) && !is_hidden(name) && owner(name, data, size) == a) {
            File f;
            f.size = size;
            set_type(&f, data);
            *saves += f.kind == SAVE;
            *data_size += size, ++*data_count;
        } else continue;
        if (remove) api->file_delete(name);
    }
    return own;
}

/* The loader takes deleted files off the OS's lists and lists the apps again. */
static void clean_up(void)
{
    api->run_app(-1);
    list_files();
}

static void load_options(void)
{
    u32 size;
    const Options *saved = api->file_find(OPTIONS_FILE, &size);
    options.magic = OPTIONS_MAGIC;
    options.theme = options.clock24 = 0;
    options_ours = !saved || (size == sizeof *saved && saved->magic == OPTIONS_MAGIC);
    if (saved && options_ours && saved->theme < THEME_COUNT) {
        options.theme = saved->theme;
        options.clock24 = saved->clock24 != 0;
    }
    stored = options;
}

static void save_options(void)
{
    if (!options_ours || (options.theme == stored.theme && options.clock24 == stored.clock24)) return;
    int failed = api->file_write(OPTIONS_FILE, &options, sizeof options);
    if (failed) {                       /* the archive is full: make room and try again */
        clean_up();
        failed = api->file_write(OPTIONS_FILE, &options, sizeof options);
    }
    if (!failed) stored = options;
}

/* Drawing */

static void fill(int x, int y, int w, int h, u16 color)
{
    api->fill_rect(x, y, w, h, color);
}

static const u16 *app_icon(const App *a)
{
    return (const u16 *)(unsigned long)(a->package + PACKAGE_ICON);
}

static void draw_big_icon(int x, int y, const u16 *icon)
{
    for (int row = 0; row < 16; row++)
        for (int column = 0; column < 16; column++, icon++)
            if (*icon != ICON_CLEAR) fb_fill(api, x + 2 * column, y + 2 * row, 2, 2, *icon);
}

/* A sheet of paper with a folded corner. */
static void draw_file_icon(int x, int y, int scale, u16 paper, u16 ink)
{
    fill(x + 2 * scale, y, 8 * scale, 16 * scale, paper);
    fill(x + 10 * scale, y + 4 * scale, 4 * scale, 12 * scale, paper);
    fill(x + 11 * scale, y + scale, scale, 2 * scale, paper);
    fill(x + 12 * scale, y + 2 * scale, scale, scale, paper);
    for (int i = 0; i < 3; i++)
        fill(x + 4 * scale, y + (6 + 3 * i) * scale, 8 * scale, scale, ink);
}

static void put_time(char *end)
{
    u32 hour, now;
    api->get_time(&hour, &now);
    minute = (int)now;
    end = put_number(end, options.clock24 ? hour : (hour + 11) % 12 + 1);
    *end++ = ':';
    if (now < 10) *end++ = '0';
    end = put_number(end, now);
    if (!options.clock24) put(end, hour < 12 ? " AM" : " PM");
}

static void draw_bar(void)
{
    char clock[12];
    fill(0, 0, 320, BAR_H, ui->bar);
    for (int i = 0; i < 4; i++)
        fill(9 + (i & 1) * 7, 6 + (i >> 1) * 7, 5, 5, ui->accent);
    api->draw_text(29, 4, "EVOKER", ui->bar_text, 2);
    put_time(clock);
    if (time_set) text_right(312, 8, clock, ui->bar_text);
}

/* The tabs sit above the F1, F2 and F3 keys, which do nothing during a question. */
static void draw_tabs(void)
{
    static const char NAMES[TABS][6] = { "APPS", "FILES", "SETUP" };
    char text[24];
    fill(0, TABS_Y, 320, 16, ui->bar);
    for (int i = 0; i < TABS && !asking; i++) {
        int x = i * 64;
        if (i == tab) {
            fill(x, TABS_Y, 64, 14, ui->page);
            fill(x, TABS_Y + 14, 64, 2, ui->accent);
        }
        api->draw_text_center(x + 32, TABS_Y + 4, NAMES[i], i == tab ? ui->text : ui->bar_text, 1);
    }
    put(put_size(text, ARCHIVE_FREE()), " FREE");
    text_right(312, TABS_Y + 4, text, ui->bar_text);
}

static int new_group(int i, int first)
{
    return tab == FILES && (i == first || files[i].kind != files[i - 1].kind);
}

static int rows_height(int first, int last)
{
    int height = 0;
    for (int i = first; i <= last; i++) height += ROW_H + (new_group(i, first) ? GROUP_H : 0);
    return height;
}

/* Keep the selection on screen, and no space below the last row. */
static void scroll(int count)
{
    int *current = &selected[tab], *first = &top[tab];
    if (*current >= count) *current = count ? count - 1 : 0;
    if (*first >= count) *first = count ? count - 1 : 0;
    if (*first < 0) *first = 0;
    if (*current < *first) *first = *current;
    while (rows_height(*first, *current) > TABS_Y - BAR_H) ++*first;
    while (*first && rows_height(*first - 1, count - 1) <= TABS_Y - BAR_H) --*first;
}

/* Move by what fits on the screen, so that no row is skipped. */
static void turn_page(int forward, int count)
{
    int *current = &selected[tab], *first = &top[tab], from = *first;
    if (!count) return;
    if (forward) {
        while (*first < count && rows_height(from, *first) <= TABS_Y - BAR_H) ++*first;
        if (*first == count) *current = count - 1;
    } else {
        while (*first && rows_height(*first - 1, from - 1) <= TABS_Y - BAR_H) --*first;
        if (!from) *current = 0;
    }
    if (*first == from || *first == count) return;
    *current += *first - from;
    if (*current >= count) *current = count - 1;
    while (rows_height(*first, *current) > TABS_Y - BAR_H) --*current;
}

static void draw_rows(void)
{
    static const char GROUPS[][10] = { "SAVES", "GAME DATA", "OTHER", "PYTHON", "APPVARS" };
    static const char LABELS[SETTINGS][10] = { "THEME", "CLOCK", "SET TIME", "ABOUT", "UNINSTALL" };
    int count = count_of(tab), current = selected[tab], first = top[tab], y = BAR_H, i;
    fill(0, BAR_H, LIST_W, TABS_Y - BAR_H, ui->page);
    for (i = first; i < count && rows_height(first, i) <= TABS_Y - BAR_H; i++, y += ROW_H) {
        int chosen = i == current;
        if (new_group(i, first)) {
            const char *name = GROUPS[files[i].kind];
            int x = 14 + (int)api->text_width(name, 1);
            api->draw_text(10, y + 5, name, ui->key, 1);
            fill(x, y + 8, LIST_W - 10 - x, 1, ui->rule);
            y += GROUP_H;
        }
        u16 color = chosen ? 0xFFFF : ui->text;
        if (chosen) {
            fill(0, y, LIST_W, ROW_H, ui->select);
            fill(0, y, 3, ROW_H, ui->accent);
        }
        if (tab == APPS) {
            const App *a = app(i);
            api->draw_sprite(10, y + 4, 16, 16, app_icon(a), ICON_CLEAR);
            api->draw_text(34, y + (ROW_H - 8 * a->scale) / 2, a->title, color, a->scale);
        } else if (tab == FILES) {
            draw_file_icon(10, y + 4, 1, chosen ? 0xFFFF : ui->muted, chosen ? ui->select : ui->page);
            api->draw_text(34, y + 4, files[i].name, color, 2);
        } else {
            api->draw_text(12, y + 4, LABELS[i], color, 2);
        }
    }
    if (i - first < count) {
        int height = TABS_Y - BAR_H, end = BAR_H + height * i / count;
        y = BAR_H + height * first / count;
        fill(LIST_W - 3, BAR_H, 3, height, ui->rule);
        fill(LIST_W - 3, y, 3, end - y, ui->accent);
    }
}

static void draw_key(int y, const char *key, const char *action)
{
    api->draw_text(PANE_X, y, key, ui->key, 1);
    api->draw_text(PANE_X + 47, y, action, ui->text, 1);
}

/* The left and right arrow keys. "<>" would look like the toggle key. */
static void draw_arrows(int y, const char *action)
{
    for (int i = 0; i < 4; i++) {
        fill(PANE_X + i, y + 3 - i, 1, 2 * i + 1, ui->key);
        fill(PANE_X + 15 - i, y + 3 - i, 1, 2 * i + 1, ui->key);
    }
    draw_key(y, "", action);
}

/* The key that confirms is never the one that asked. */
static void draw_question(const char *title, const char *text, const char *key, const char *yes)
{
    fill(LIST_W, BAR_H, 320 - LIST_W, 24, WARN);
    api->draw_text(PANE_X, BAR_H + 8, title, 0xFFFF, 1);
    paragraph(BAR_H + 34, text, ui->text);
    draw_key(194, key, yes);
    draw_key(208, "CLEAR", "Keep");
}

static void draw_app(const App *a)
{
    char text[128];
    int count, saves;
    u32 data, own = app_files(a, &data, &count, &saves, 0);
    if (asking) {
        char *end = put(text, a->title);
        if (count) end = put(put_number(put(end, " and "), (u32)count), count > 1 ? " data files" : " data file");
        end = put_size(put(end, saves ? "\n\nIncludes saves.\n\nFrees " : "\n\nFrees "), own + data);
        put(end, "\n\nThis cannot be undone.");
        draw_question("DELETE APP?", text, "ENTER", "Delete");
        return;
    }
    draw_big_icon(PANE_X, BAR_H + 10, app_icon(a));
    api->draw_text(PANE_X + 42, BAR_H + 15, "SIZE", ui->muted, 1);
    put_size(text, own + data);
    api->draw_text(PANE_X + 42, BAR_H + 27, text, ui->text, 1);
    int y = paragraph(BAR_H + 54, a->desc, ui->text);
    if (data) {
        api->draw_text(PANE_X, y + 8, "App", ui->muted, 1);
        put_size(text, own);
        api->draw_text(PANE_X + 42, y + 8, text, ui->text, 1);
        api->draw_text(PANE_X, y + 20, "Data", ui->muted, 1);
        put_size(text, data);
        api->draw_text(PANE_X + 42, y + 20, text, ui->text, 1);
    }
    draw_key(180, "ENTER", "Run");
    draw_key(194, "DEL", "Delete");
    draw_key(208, "CLEAR", "Exit");
}

static void draw_file(const File *f)
{
    char text[128], title[24];
    const App *a = f->owner;
    file_title(f, title);
    if (asking) {
        char *end = put(put(put(text, f->name), "\n"), f->type);
        if (title[0]) end = put(put(end, "\n"), title);
        if (a && f->kind != SAVE) end = put(put(put(end, "\n\n"), a->title), " uses it.");
        end = put_size(put(end, "\n\nFrees "), f->size);
        put(end, "\n\nThis cannot be undone.");
        draw_question("DELETE FILE?", text, "ENTER", "Delete");
        return;
    }
    draw_file_icon(PANE_X, BAR_H + 10, 2, ui->muted, ui->pane);
    api->draw_text(PANE_X + 42, BAR_H + 15, "SIZE", ui->muted, 1);
    put_size(text, f->size);
    api->draw_text(PANE_X + 42, BAR_H + 27, text, ui->text, 1);
    int y = BAR_H + 54;
    if (title[0]) y = paragraph(y, title, ui->text);
    y = paragraph(y, f->type, title[0] ? ui->muted : ui->text);
    if (a) {
        api->draw_text(PANE_X, y + 8, "USED BY", ui->muted, 1);
        paragraph(y + 20, a->title, ui->text);
    }
    draw_key(194, "DEL", "Delete");
    draw_key(208, "CLEAR", "Back");
}

static void draw_choice(int y, const char *name, int chosen)
{
    if (chosen) fill(LIST_W, y - 3, 3, 13, ui->accent);
    api->draw_text(PANE_X, y, name, chosen ? ui->text : ui->muted, 1);
}

static void draw_setting(int row)
{
    if (row == THEME) {
        for (int i = 0; i < THEME_COUNT; i++) {
            int y = BAR_H + 12 + i * 18;
            draw_choice(y, THEMES[i].name, i == options.theme);
            fill(288, y - 1, 8, 9, THEMES[i].page);
            fill(296, y - 1, 8, 9, THEMES[i].select);
            fill(304, y - 1, 8, 9, THEMES[i].accent);
        }
        draw_arrows(208, "Change");
    } else if (row == CLOCK) {
        draw_choice(BAR_H + 12, "12-HOUR", !options.clock24);
        draw_choice(BAR_H + 30, "24-HOUR", options.clock24);
        draw_arrows(208, "Change");
    } else if (row == SET_TIME) {
        char clock[12];
        put_time(clock);
        api->draw_text(PANE_X, BAR_H + 12, clock, ui->text, 1);
        paragraph(BAR_H + 32, "Resets to 12:00 AM on reboot.", ui->muted);
        draw_arrows(194, "Hour");
        draw_key(208, "- +", "Minute");
    } else if (row == ABOUT) {
        api->draw_text(PANE_X, BAR_H + 10, "EVOKER", ui->key, 2);
        int y = paragraph(BAR_H + 28, EVOKER_VERSION, ui->muted);
        api->draw_text(PANE_X, y + 3, "BY", ui->muted, 1);
        y = paragraph(y + 15, "Adam Hassan\n@adamkadaban", ui->text);
        draw_arrows(y + 10, "Page");
        draw_key(y + 24, "A-Z", "Jump");
        paragraph(y + 46, "Build apps with the EVO SDK.", ui->muted);
    } else if (asking) {
        draw_question("UNINSTALL?", "Deletes EVOKER, its apps, saves, and app data. Python files stay.\n\n"
                      "This cannot be undone.", "DEL", "Delete");
    } else {
        paragraph(BAR_H + 12, "Deletes EVOKER, its apps, saves, and app data. Python programs and other files stay.\n\n"
                  "Reboot afterwards to restore the stock home screen.", ui->text);
        draw_key(208, "ENTER", "Next");
    }
}

static void draw(void)
{
    int count = count_of(tab), *current = &selected[tab];
    ui = &THEMES[options.theme];
    scroll(count);
    draw_bar();
    draw_rows();
    fill(LIST_W, BAR_H, 320 - LIST_W, TABS_Y - BAR_H, count ? ui->pane : ui->page);
    if (!count) {
        api->draw_text(12, BAR_H + 12, tab == APPS ? "NO APPS" : "NO FILES", ui->text, 2);
        api->draw_text(12, BAR_H + 36, tab == APPS ? "Install apps from your computer."
                       : "App data and Python files appear here.", ui->muted, 1);
    } else if (tab == SETUP) draw_setting(*current);
    else if (tab == APPS) draw_app(app(*current));
    else draw_file(&files[*current]);
    draw_tabs();
    api->present();
}

static void draw_uninstalled(void)
{
    api->clear(ui->page);
    api->draw_text_center(160, 84, "EVOKER REMOVED", ui->text, 2);
    api->draw_text_center(160, 116, "Reboot the calculator to", ui->muted, 1);
    api->draw_text_center(160, 128, "restore the home screen.", ui->muted, 1);
    api->draw_text_center(160, 156, "CLEAR  Exit", ui->accent, 1);
    api->present();
}

/* Input */

/* The next key, with repeats while an arrow, + or - is held, or 0 when the minute changes. */
static int next_key(void)
{
    for (;;) {
        u32 key = api->poll_key(), now = api->ticks(), hour, time;
        if (key) {
            held = key;
            held_at = now + REPEAT_DELAY_MS;
            return (int)key;
        }
        if (!((held >= K_DOWN && held <= K_UP) || held == K_ADD || held == K_SUB) ||
            !api->key_down((u16)held)) {
            held = 0;
        } else if ((s32)(now - held_at) >= 0) {
            held_at = now + REPEAT_MS;
            return (int)held;
        }
        api->get_time(&hour, &time);
        if ((int)time != minute) return 0;
        api->delay_ms(5);
    }
}

/* Select the next name that starts with the letter on this key. */
static void jump_to_letter(int key)
{
    static const u8 KEYS[26] = {
        K_MATH, K_FRAC, K_PRGM, K_POW, K_SIN, K_COS, K_TAN, K_DIV, K_SQUARE, K_COMMA,
        K_LPAREN, K_RPAREN, K_MUL, K_LOG, K_D7, K_D8, K_D9, K_SUB, K_LN, K_D4, K_D5, K_D6,
        K_ADD, K_STO, K_D1, K_D2,
    };
    int letter = 0, count = count_of(tab);
    while (letter < 26 && KEYS[letter] != key) letter++;
    if (letter == 26 || tab == SETUP) return;
    for (int i = 1; i <= count; i++) {
        int at = (selected[tab] + i) % count;
        char c = tab == APPS ? app(at)->title[0] : files[at].name[0];
        if ((c & ~0x20) == 'A' + letter) {
            selected[tab] = at;
            return;
        }
    }
}

static void move_time(int hours, int minutes)
{
    u32 hour, now;
    api->get_time(&hour, &now);
    api->set_time((hour + 24 + (u32)hours) % 24, (now + 60 + (u32)minutes) % 60);
    time_set = 1;
}

static void change_setting(int step)
{
    if (selected[SETUP] == THEME)
        options.theme = (u8)((options.theme + THEME_COUNT + step) % THEME_COUNT);
    else if (selected[SETUP] == CLOCK)
        options.clock24 ^= 1;
    else if (selected[SETUP] == SET_TIME)
        move_time(step, 0);
}

static void delete_selected(void)
{
    u32 size;
    int count, saves;
    if (tab == APPS) app_files(app(selected[tab]), &size, &count, &saves, 1);
    else api->file_delete(files[selected[tab]].name);
    clean_up();
}

/* The loader deletes apps and its own files. Data files are listed here. */
static void uninstall(void)
{
    u32 size;
    int count, saves;
    for (int i = 0; i < count_of(APPS); i++) app_files(app(i), &size, &count, &saves, 1);
    clean_up();
    api->uninstall();
}

static void open_tab(int which)
{
    if (tab == SETUP) save_options();
    tab = which;
}

__attribute__((section(".text.entry"))) int app_main(AppAPI *table)
{
    api = table;
    tab = APPS;
    asking = 0;
    held = 0;
    load_options();
    list_files();
    for (;;) {
        draw();
        int key = next_key(), count = count_of(tab), *current = &selected[tab];
        if (asking) {
            int yes = tab == SETUP ? K_DEL : K_ENTER;
            if (key == yes || key == K_CLEAR) asking = 0;
            if (key != yes) continue;
            if (tab != SETUP) {
                delete_selected();
                continue;
            }
            uninstall();
            draw_uninstalled();
            while (api->wait_key() != K_CLEAR) { }
            return 0;
        }
        switch (key) {
        case 0:
            break;
        case K_CLEAR:
            if (tab == APPS) return 0;
            open_tab(APPS);
            break;
        case K_F1:
            open_tab(APPS);
            break;
        case K_F2:
            open_tab(FILES);
            break;
        case K_F3:
        case K_MODE:
            open_tab(SETUP);
            break;
        case K_UP:
            if (*current) --*current;
            break;
        case K_DOWN:
            if (*current + 1 < count) ++*current;
            break;
        case K_LEFT:
            if (tab == SETUP) change_setting(-1);
            else turn_page(0, count);
            break;
        case K_RIGHT:
            if (tab == SETUP) change_setting(1);
            else turn_page(1, count);
            break;
        case K_DEL:
            asking = tab != SETUP && count;
            break;
        case K_ENTER:
            if (tab == SETUP) {
                if (*current == UNINSTALL) asking = 1;
                else if (*current != SET_TIME) change_setting(1);
            } else if (tab == APPS && count) {
                api->run_app(*current);
                list_files();           /* the app may have written some */
            }
            break;
        case K_ADD:
        case K_SUB:
            if (tab == SETUP) {
                if (*current == SET_TIME) move_time(0, key == K_ADD ? 1 : -1);
                break;
            }                           /* these are also the W and R keys */
            /* fall through */
        default:
            jump_to_letter(key);
        }
    }
}
