#include "evo_api.h"
#include "evo_lib.h"

#define VISIBLE 8
#define ROW_H 24
#define LIST_Y 29

/* RGB565 palette */
#define INK       0x0820   /* #0d0506 page background */
#define PAPER     0x1861   /* #1c0e0b panel background */
#define COBALT    0xC283   /* #c4501a primary burnt orange */
#define MINT      0xEBC5   /* #ed782b bright ember accent */
#define MUTED     0xACB1   /* #a8968c warm muted text */
#define TILE      0xEEB9   /* #e8d6c8 cream heading / key tile */
#define RULE      0x4943   /* #4a2a1e warm border */

/* Fixed resident offsets (kept in sync with evoker/tools/evopack.py). */
#define LAYOUT_API_TABLE_OFF 0xF00
#define LAYOUT_CATALOG_OFF 0x2580
#define LAYOUT_CATALOG_ENTRY_SIZE 72
#define LAYOUT_MAX_APPS 16

typedef struct {
    char name[16];
    char desc[40];
    u8 scale;
    u8 icon[8];
    u8 pad[7];
} AppCatalogEntry;
typedef char evo_catalog_entry_size_check[
    (sizeof(AppCatalogEntry) == LAYOUT_CATALOG_ENTRY_SIZE) ? 1 : -1];

static const AppCatalogEntry *app_catalog(AppAPI *api) {
    const u8 *base = (const u8 *)api - LAYOUT_API_TABLE_OFF;
    return (const AppCatalogEntry *)(base + LAYOUT_CATALOG_OFF);
}

static int selected = 0;
static int top = 0;
static int menu_sel = 0;

enum {
    SCR_LIST = 0,
    SCR_MENU,
    SCR_ABOUT,
    SCR_UNINSTALL,
    SCR_UNINSTALLED,
};

static int screen = SCR_LIST;

/* Every 640-byte scanline has five 128-byte chunks. Keep a halfword
 * fallback for a direct surface with only RGB565 alignment. */
static void fill_band(AppAPI *api, int y, int rows, u16 color) {
    if ((u32)y >= 240 || !rows || (u32)rows > (u32)(240 - y)) return;
    volatile u16 *p = api->fb + 320 * y;
    volatile u16 *end = p + 320 * rows;
#ifdef __thumb__
    if (!((u32)p & 3) && rows) {
        u32 pair = color | ((u32)color << 16);
        __asm__ volatile(
            "mov r4, %2\n mov r5, %2\n mov r6, %2\n mov r7, %2\n"
            "1:\n .rept 8\n stmia %0!, {r4-r7}\n .endr\n"
            "cmp %0, %1\n bne 1b"
            : "+&r"(p) : "r"(end), "r"(pair) : "r4","r5","r6","r7","memory","cc");
        return;
    }
#endif
    while (p != end) {
        p[0] = color; p[1] = color; p[2] = color; p[3] = color;
        p[4] = color; p[5] = color; p[6] = color; p[7] = color;
        p += 8;
    }
}

static void draw_header(AppAPI *api, const char *title) {
    fill_band(api, 0, 27, INK);
    fill_band(api, 27, 2, MINT);
    for (int i = 0; i < 4; i++)
        fb_fill(api, 10 + (i % 2) * 7, 7 + (i / 2) * 7, 5, 5, MINT);
    api->draw_text(32, 5, title, C_WHITE, 2);
}

static void draw_hint(AppAPI *api, int x, const char *key, const char *action) {
    int w = (int)api->text_width(key, 1) + 6;
    fb_fill(api, x, 228, w, 11, TILE);
    api->draw_text(x + 3, 230, key, INK, 1);
    api->draw_text(x + w + 5, 230, action, TILE, 1);
}

static void draw_list_rows(AppAPI *api, int count, int first, int end) {
    const AppCatalogEntry *apps = app_catalog(api);
    for (int i = first; i < end; i++) {
        int idx = top + i;
        int y = LIST_Y + i * ROW_H;
        int sel = (idx == selected);
        fill_band(api, y, ROW_H, sel ? COBALT : PAPER);
        if (sel) {
            fb_fill(api, 313, y, 7, ROW_H, PAPER);
            fb_fill(api, 0, y, 4, ROW_H, MINT);
        } else {
            fb_fill(api, 38, y + ROW_H - 1, 265, 1, RULE);
        }
        fb_fill(api, 9, y + 2, 20, 20, sel ? C_WHITE : TILE);
        api->draw_icon(11, y + 4, apps[idx].icon, COBALT, 2);
        int scale = apps[idx].scale;
        api->draw_text(38, y + (ROW_H - 8 * scale) / 2,
                       apps[idx].name, sel ? C_WHITE : TILE, scale);
        api->draw_text(172, y + 8, apps[idx].desc, sel ? C_WHITE : MUTED, 1);
    }

    if (count > VISIBLE) {
        int track_y = LIST_Y + 2;
        int track_h = VISIBLE * ROW_H - 4;
        int thumb_h = track_h * VISIBLE / count;
        if (thumb_h < 10) thumb_h = 10;
        int thumb_y = track_y + (track_h - thumb_h) * top / (count - VISIBLE);
        int lo = LIST_Y + first * ROW_H, hi = LIST_Y + end * ROW_H;
        int a = track_y > lo ? track_y : lo, b = track_y + track_h < hi ? track_y + track_h : hi;
        fb_fill(api, 316, a, 2, b-a, RULE);
        a = thumb_y > lo ? thumb_y : lo; b = thumb_y + thumb_h < hi ? thumb_y + thumb_h : hi;
        fb_fill(api, 315, a, 4, b-a, MINT);
    }
}

static void draw_list(AppAPI *api, int count) {
    if (selected < top) top = selected;
    if (selected >= top + VISIBLE) top = selected - VISIBLE + 1;
    int last_top = count > VISIBLE ? count - VISIBLE : 0;
    if (top > last_top) top = last_top;
    if (top < 0) top = 0;
    int rows = count - top < VISIBLE ? count - top : VISIBLE;
    draw_header(api, "EVOKER");
    draw_list_rows(api, count, 0, rows);
    int y = LIST_Y + rows * ROW_H;
    fill_band(api, y, 223 - y, PAPER);
    if (!count) api->draw_text_center(160, 112, "NO APPS INSTALLED", MUTED, 1);
    fill_band(api, 223, 17, INK);
    if (count) draw_hint(api, 8, "ENTER", "RUN");
    draw_hint(api, 124, "F1", "MENU");
    draw_hint(api, 232, "CLEAR", "EXIT");
}

static void draw_menu(AppAPI *api) {
    fill_band(api, LIST_Y, 223 - LIST_Y, PAPER);
    draw_header(api, "EVOKER");
    for (int i = 0; i < 2; i++) {
        int y = LIST_Y + 8 + i * 34;
        int sel = (i == menu_sel);
        if (sel) {
            fb_fill(api, 8, y, 304, 28, COBALT);
            fb_fill(api, 8, y, 4, 28, MINT);
        } else {
            fb_fill(api, 20, y + 27, 284, 1, RULE);
        }
        if (i == 0) {
            api->draw_text(20, y + 2, "ABOUT", sel ? C_WHITE : TILE, 2);
            api->draw_text(20, y + 19, "CREDITS AND CONTROLS", sel ? C_WHITE : MUTED, 1);
        } else {
            api->draw_text(20, y + 2, "UNINSTALL EVOKER", sel ? C_WHITE : TILE, 2);
            api->draw_text(20, y + 19, api->uninstall ? "REMOVE TILE AND SNAPSHOT" : "UNAVAILABLE",
                           sel ? C_WHITE : MUTED, 1);
        }
    }
    fill_band(api, 223, 17, INK);
    draw_hint(api, 8, "ENTER", "SELECT");
    draw_hint(api, 200, "CLEAR", "BACK");
}

static void about_row(AppAPI *api, int y, const char *key, const char *action) {
    fb_fill(api, 16, y, 82, 15, TILE);   /* widest key "F1 / CLEAR" = 69 px + 6 px pads */
    api->draw_text(22, y + 4, key, INK, 1);
    api->draw_text(104, y + 4, action, TILE, 1);
}

static void draw_about(AppAPI *api) {
    draw_header(api, "ABOUT");
    fill_band(api, LIST_Y, 223 - LIST_Y, PAPER);
    api->draw_text(16, 43, "TI-84 EVO", MINT, 1);
    api->draw_text(16, 59, "EVOKER", TILE, 3);
    api->draw_text(16, 89, "BY ADAM HASSAN (@adamkadaban)", MUTED, 1);
    fb_fill(api, 16, 105, 288, 1, RULE);
    api->draw_text(16, 115, "LAUNCHER CONTROLS", MINT, 1);
    about_row(api, 131, "UP / DOWN", "SELECT AN APP");
    about_row(api, 151, "ENTER", "RUN SELECTED APP");
    about_row(api, 171, "F1 / CLEAR", "MENU / EXIT");
    api->draw_text(16, 198, "BUILD YOUR OWN APPS WITH THE EVO SDK", MUTED, 1);
    fill_band(api, 223, 17, INK);
    draw_hint(api, 8, "CLEAR", "BACK TO MENU");
}

static void draw_uninstall(AppAPI *api) {
    draw_header(api, "UNINSTALL");
    fill_band(api, LIST_Y, 223 - LIST_Y, PAPER);
    api->draw_text_center(160, 48, "UNINSTALL EVOKER?", TILE, 2);
    api->draw_text_center(160, 86, "Removes the home tile, hooks", MUTED, 1);
    api->draw_text_center(160, 102, "and the persistent snapshot.", MUTED, 1);
    api->draw_text_center(160, 126, "The calculator returns to the", MUTED, 1);
    api->draw_text_center(160, 142, "stock home screen on restart.", MUTED, 1);
    api->draw_text_center(160, 178, "THIS CANNOT BE UNDONE", MINT, 1);
    fill_band(api, 223, 17, INK);
    draw_hint(api, 8, "ENTER", "UNINSTALL");
    draw_hint(api, 200, "CLEAR", "BACK");
}

static void draw_uninstalled(AppAPI *api) {
    draw_header(api, "EVOKER");
    fill_band(api, LIST_Y, 223 - LIST_Y, PAPER);
    api->draw_text_center(160, 72, "EVOKER UNINSTALLED", TILE, 2);
    api->draw_text_center(160, 104, "Restart the calculator to return", MUTED, 1);
    api->draw_text_center(160, 120, "to the stock home screen.", MUTED, 1);
    fill_band(api, 223, 17, INK);
    draw_hint(api, 8, "CLEAR", "EXIT");
}

EVO_ENTRY {
    if (!api || api->api_version < 3) return -1;
    selected = 0;
    top = 0;
    menu_sel = 0;
    screen = SCR_LIST;
    int old = -1;
    for (;;) {
        /* Check required API pointers before drawing and after a child app returns. */
        if (!api->fb || !api->draw_text || !api->draw_text_center ||
            !api->draw_icon || !api->text_width ||
            !api->present || !api->wait_key || !api->run_app) return -1;
        int count = (int)api->app_count;
        if (count > LAYOUT_MAX_APPS) count = LAYOUT_MAX_APPS;
        if (selected >= count) selected = count ? count - 1 : 0;
        if (old >= 0 && api->api_version >= 4 && api->present_rows) {
            /* Only list moves retain the old frame. A viewport change
             * invalidates all eight rows, including the scroll thumb. */
            int row, n;
            if (selected < top || selected >= top + VISIBLE) {
                top = selected < top ? selected : selected - VISIBLE + 1;
                row = 0;
                n = VISIBLE;
            } else {
                row = (old < selected ? old : selected) - top;
                n = 2;
            }
            draw_list_rows(api, count, row, row + n);
            api->present_rows(LIST_Y + row * ROW_H, n * ROW_H);
        } else {
            if (screen == SCR_LIST) draw_list(api, count);
            else if (screen == SCR_MENU) draw_menu(api);
            else if (screen == SCR_ABOUT) draw_about(api);
            else if (screen == SCR_UNINSTALL) draw_uninstall(api);
            else draw_uninstalled(api);
            api->present();
        }
        old = -1;
        u16 k;
wait_again:
        k = api->wait_key();

        if (screen == SCR_LIST) {
            if (k == K_CLEAR) {
                if (api->ensure_persistent) api->ensure_persistent();
                return 0;
            }
            if (k == K_F5) {
                if (!api->checkpoint) return -1;
                api->checkpoint();
                return 0;
            }
            if (k == K_F1) { menu_sel = 0; screen = SCR_MENU; continue; }
            if (k == K_UP) {
                if (selected == 0) goto wait_again;
                old = selected;
                selected--;
                continue;
            }
            if (k == K_DOWN) {
                if (selected + 1 >= count) goto wait_again;
                old = selected;
                selected++;
                continue;
            }
            if (k == K_ENTER) {
                if (selected >= count) goto wait_again;
                api->run_app(selected);
                continue;
            }
        } else if (screen == SCR_MENU) {
            if (k == K_CLEAR) { screen = SCR_LIST; continue; }
            if (k == K_UP) {
                if (menu_sel == 0) goto wait_again;
                menu_sel--;
                continue;
            }
            if (k == K_DOWN) {
                if (menu_sel == 1) goto wait_again;
                menu_sel++;
                continue;
            }
            if (k == K_ENTER) {
                if (menu_sel == 0) screen = SCR_ABOUT;
                else {
                    if (!api->uninstall) goto wait_again;
                    screen = SCR_UNINSTALL;
                }
                continue;
            }
        } else if (screen == SCR_ABOUT) {
            if (k == K_CLEAR || k == K_ENTER || k == K_F1) {
                screen = SCR_MENU;
                continue;
            }
        } else if (screen == SCR_UNINSTALL) {
            if (k == K_CLEAR) { screen = SCR_MENU; continue; }
            if (k == K_ENTER) {
                if (api->uninstall) {
                    api->uninstall();
                    screen = SCR_UNINSTALLED;
                } else {
                    screen = SCR_MENU;
                }
                continue;
            }
        } else if (screen == SCR_UNINSTALLED) {
            if (k == K_CLEAR || k == K_ENTER) return 0;
        }
        goto wait_again;  /* No visual change; keep the presented frame. */
    }
}
