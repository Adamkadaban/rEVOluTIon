/* Game Boy emulator for the TI-84 Evo: the list of games, the main loop and the menu. */
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "evo_keys.h"
#include "evo_runtime.h"

#define FRAME_US 16743                  /* 59.7275 frames a second */


/* The four shades of the first Game Boy. */
#define RGB(r, g, b) ((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3)
#define LIGHT   RGB(224, 248, 208)
#define MIDDLE  RGB(52, 104, 86)
#define DARK    RGB(8, 24, 32)

AppAPI *api;
Gb gb;
static EvoKeys keys;

/* ---- Colors for Game Boy games ---- */

enum { COLORS_AUTO, COLORS_GRAY, COLORS_GREEN, COLORS_COUNT };
static const char *const color_names[COLORS_COUNT] = { "Auto", "Gray", "Green" };

static const uint16_t gray[4] = { 0xFFFF, RGB(170, 170, 170), RGB(85, 85, 85), 0 };
static const uint16_t green[4] = { LIGHT, RGB(136, 192, 112), MIDDLE, DARK };
/* The palettes that a Game Boy Color uses for these games. */
static const uint16_t red[4] = { 0xFFFF, RGB(255, 132, 132), RGB(148, 58, 58), 0 };
static const uint16_t blue[4] = { 0xFFFF, RGB(99, 165, 255), RGB(0, 0, 255), 0 };
static const uint16_t leaf[4] = { 0xFFFF, RGB(123, 255, 49), RGB(0, 132, 0), 0 };
static const uint16_t yellow[4] = { 0xFFFF, RGB(255, 255, 0), RGB(255, 0, 0), 0 };
static const uint16_t gold[4] = { 0xFFFF, RGB(255, 173, 99), RGB(132, 49, 0), 0 };

static char title[24];
static const Rom *rom;

static void set_colors(void)
{
    const uint16_t *use[3] = { gray, gray, gray };
    if (settings.colors == COLORS_GREEN) {
        use[0] = use[1] = use[2] = green;
    } else if (settings.colors == COLORS_AUTO) {
        if (!strcmp(title, "POKEMON RED")) { use[0] = use[2] = red; use[1] = leaf; }
        else if (!strcmp(title, "POKEMON BLUE")) { use[0] = use[2] = blue; use[1] = red; }
        else if (!strcmp(title, "POKEMON YELLOW")) use[0] = use[1] = use[2] = yellow;
        else if (!strcmp(title, "TETRIS")) use[0] = use[1] = use[2] = yellow;
        else if (!strncmp(title, "SUPER MARIOLAND", 15)) { use[0] = gold; use[1] = red; use[2] = blue; }
    }
    for (int i = 0; i < 3; i++) memcpy(gb.dmg[i], use[i], sizeof gb.dmg[i]);
    gb_recolor(&gb);
}

/* The 2-in-1 cartridge changes games while it runs. Its menu has no title of its own. */
static void check_title(void)
{
    static uint8_t base = 0xFF;
    if (gb.s.multi_base == base) return;
    base = gb.s.multi_base;
    if (gb.multicart && !base) memcpy(title, rom->title, sizeof title);
    else gb_title(&gb, title);
    set_colors();
}

/* ---- Messages ---- */

static const char *message;
static uint32_t message_until;

/* A line of text below the picture, or on it if that fills the display. */
static void strip(int y, int x, const char *text)
{
    int width = (int)api->text_width(text, 1);
    if (x < 0) x = (320 - width) / 2;
    api->fill_rect(x - 4, y, width + 8, 12, 0);
    api->draw_text(x, y + 2, text, 0xFFFF, 1);
}

static void clear_strips(void)
{
    if (screen_mode == SCREEN_FILL) {
        video_repaint();
        return;
    }
    api->fill_rect(0, 0, 320, 12, 0);
    api->fill_rect(0, 228, 320, 12, 0);
}

void notify(const char *text, int failed)
{
    if (message) clear_strips();
    message = text;
    message_until = api->ticks() + (failed ? 10000 : 2500);
    strip(228, -1, text);
}

static void message_tick(uint32_t now)
{
    if (!message) return;
    if ((int32_t)(now - message_until) >= 0) {
        message = 0;
        clear_strips();
    } else if (screen_mode == SCREEN_FILL) {
        strip(228, -1, message);
    }
}

/* ---- Keys ---- */

static const struct { uint8_t key, button; } buttons[] = {
    { K_UP, GB_UP }, { K_DOWN, GB_DOWN }, { K_LEFT, GB_LEFT }, { K_RIGHT, GB_RIGHT },
    { K_2ND, GB_A }, { K_ALPHA, GB_B }, { K_MODE, GB_START }, { K_ENTER, GB_START },
    { K_XT, GB_SELECT }, { K_DEL, GB_SELECT },
};

static uint32_t menu_closed;

/* A press lasts for a few frames at least, so that games see quick taps. The menu of
 * the 2-in-1 cartridge looks only every ninth frame. Keys are
 * ignored just after our own menu closes. */
static uint8_t read_buttons(void)
{
    static uint8_t left[8];
    uint8_t now = 0, shortest = gb.multicart && !gb.s.multi_base ? 10 : 4;
    if (api->ticks() - menu_closed < 250) return 0;
    for (unsigned i = 0; i < sizeof buttons / sizeof *buttons; i++)
        if (evo_key_held(&keys, buttons[i].key)) now |= buttons[i].button;
    for (unsigned i = 0; i < 8; i++) {
        if (now >> i & 1) {
            if (!left[i]) left[i] = shortest;
            else if (left[i] > 1) left[i]--;
        } else if (left[i]) {
            left[i]--;
            if (left[i]) now |= 1u << i;
        }
    }
    return now;
}

/* ---- Menu ---- */

#define LIST_X 12
#define HELP_Y 210

static void draw_page(const char *name)
{
    int large = api->text_width(name, 2) <= 320 - 2 * LIST_X;
    api->clear(LIGHT);
    api->fill_rect(0, 0, 320, 32, DARK);
    api->draw_text(LIST_X, large ? 8 : 12, name, LIGHT, large ? 2 : 1);
}

static void draw_help(const char *first, const char *second)
{
    api->fill_rect(0, HELP_Y, 320, 240 - HELP_Y, LIGHT);
    api->draw_text(LIST_X, HELP_Y, first, DARK, 1);
    api->draw_text(LIST_X, HELP_Y + 14, second, DARK, 1);
}

enum { RESUME, SAVE_STATE, LOAD_STATE, SCREEN, COLORS, SPEED, RESET, QUIT, ITEMS };

/* A state has the whole 2-in-1 cartridge in it, with the saves of both games. */
static const struct { uint8_t y; const char *name, *confirm, *multi_name, *multi_confirm; } items[ITEMS] = {
    { 48, "Resume", 0, 0, 0 },
    { 66, "Save state", "Overwrite the saved state?", 0, "Overwrite? Both games share one state." },
    { 84, "Load state", "Load? In-game saves are reverted too.", 0, "Load? Both games' saves are reverted." },
    { 108, "Screen", 0, 0, 0 },
    { 126, "Colors", 0, 0, 0 },
    { 144, "Show FPS", 0, 0, 0 },
    { 168, "Reset", "Reset? Unsaved progress is lost.", "Switch game", "Switch? Unsaved progress is lost." },
    { 186, "Save and quit", 0, 0, 0 },
};
static const char *const screen_names[SCREEN_MODES] = { "Fit", "Fill", "Small" };

#define LIST_END 136
#define PREVIEW_X 148

static void draw_item(int i, int selected)
{
    int y = items[i].y;
    const char *value = 0;
    uint16_t color = selected ? LIGHT : DARK;
    if (i == LOAD_STATE && !state_exists('Z')) value = "None";
    if (i == SCREEN) value = screen_names[settings.screen];
    if (i == COLORS) value = gb.color ? "From game" : color_names[settings.colors];
    if (i == SPEED) value = settings.speed ? "On" : "Off";
    api->fill_rect(0, y - 4, LIST_END + 4, 16, selected ? MIDDLE : LIGHT);
    api->draw_text(LIST_X, y, gb.multicart && items[i].multi_name ? items[i].multi_name : items[i].name,
                   color, 1);
    if (value) api->draw_text(LIST_END - (int)api->text_width(value, 1), y, value, color, 1);
}

static void draw_keys(void)
{
    draw_help("2ND: A   ALPHA: B   MODE: Start   X,T: Select", "CLEAR: menu   ZOOM: fast forward");
}

static void draw_preview(void)
{
    api->fill_rect(PREVIEW_X - 1, items[0].y - 5, GB_W + 2, GB_H + 2, DARK);
    video_preview(PREVIEW_X, items[0].y - 4);
}

/* Returns 0 if something could not be stored. */
static int keep_everything(void)
{
    int saved = battery_save(), kept = state_save('Y');
    settings_save();
    return saved == SAVE_OK && kept == SAVE_OK;
}

/* Returns 1 to quit. */
static int menu(void)
{
    int selected = 0, sure = 0, quit = 0;

    settings.screen = screen_mode;
    if (gb.blank) memset(picture, GB_WHITE, sizeof picture);
    draw_page(title[0] ? title : "GAME BOY");
    for (int i = 0; i < ITEMS; i++) draw_item(i, i == selected);
    draw_preview();
    draw_keys();
    evo_keys_settle(api, &keys);
    for (;;) {
        api->delay_ms(15);
        evo_keys_scan(api, &keys);
        if (keys.quit) return 1;
        if (evo_key_pressed(&keys, K_CLEAR)) break;
        int step = evo_key_pressed(&keys, K_DOWN) - evo_key_pressed(&keys, K_UP);
        int change = evo_key_pressed(&keys, K_RIGHT) - evo_key_pressed(&keys, K_LEFT);
        int choose = evo_key_pressed(&keys, K_2ND) || evo_key_pressed(&keys, K_ENTER);
        if (step || ((sure || quit) && evo_key_pressed(&keys, K_ALPHA))) {
            draw_item(selected, 0);
            selected = (selected + step + ITEMS) % ITEMS;
            sure = quit = 0;
            draw_item(selected, 1);
            draw_keys();
            continue;
        }
        if (choose && selected >= SCREEN && selected <= SPEED) change = 1;
        if (change && selected == SCREEN)
            settings.screen = (settings.screen + change + SCREEN_MODES) % SCREEN_MODES;
        if (change && selected == COLORS && !gb.color) {
            settings.colors = (settings.colors + change + COLORS_COUNT) % COLORS_COUNT;
            set_colors();
            draw_preview();
        }
        if (change && selected == SPEED) settings.speed ^= 1;
        if (change) draw_item(selected, 1);
        if (!choose) continue;

        if (selected == LOAD_STATE && !state_exists('Z')) {
            draw_help("No saved state.", "");
            continue;
        }
        if (selected == RESET && gb.multicart && !gb.s.multi_base) break;   /* already there */
        if (items[selected].confirm && !sure && (selected != SAVE_STATE || state_exists('Z'))) {
            sure = 1;
            draw_help(gb.multicart ? items[selected].multi_confirm : items[selected].confirm,
                      "2ND: yes   ALPHA: no");
            continue;
        }
        sure = 0;
        if (selected == RESUME) break;
        if (selected == QUIT) {
            draw_help("Saving...", "");
            if (quit || keep_everything()) return 2;
            quit = 1;
            draw_help("Save failed. Quit anyway?", "2ND: yes   ALPHA: no");
        } else if (selected == SAVE_STATE) {
            draw_help("Saving...", "");
            int result = state_save('Z');
            draw_item(LOAD_STATE, 0);
            draw_help(result == SAVE_OK ? "State saved." :
                      result == SAVE_FULL ? "Save failed: archive full." : "Save failed.", "");
        } else if (selected == LOAD_STATE) {
            if (!state_load('Z')) break;
            draw_help("Load failed: the saved state is damaged.", "");
        } else if (selected == RESET) {
            gb_reset(&gb);
            break;
        }
    }
    screen_mode = settings.screen;
    evo_keys_settle(api, &keys);
    menu_closed = api->ticks();
    message = 0;
    video_reset();
    check_title();
    video_repaint();
    return 0;
}

/* ---- Main loop ---- */

/* Returns 2 if everything is stored already. */
static int play(void)
{
    uint32_t due = api->ticks() * 1000, skipped = 0;
    uint32_t speed_from = api->ticks(), frames = 0, shown = 0;
#ifdef BENCH
    uint32_t idle = 0;
#endif

    for (;;) {
        evo_keys_scan(api, &keys);
        if (keys.quit) return 1;
        if (evo_key_pressed(&keys, K_CLEAR)) {
            int result = menu();
            if (result) return result;
            due = api->ticks() * 1000;
            speed_from = api->ticks();
            frames = shown = 0;
        }
        int turbo = evo_key_held(&keys, K_F3);

        gb.buttons = read_buttons();
        gb_run_frame(&gb);
        if (gb.blank && !gb.skip) video_blank();
        check_title();
        battery_note();
        frames++;
        shown += !gb.skip;

        uint32_t now = api->ticks();
        message_tick(now);
        if (settings.speed && now - speed_from >= 1000) {
            char text[32];
            uint32_t time = now - speed_from;
            snprintf(text, sizeof text, "%u%%  %u fps", (unsigned)(frames * (FRAME_US / 10) / time),
                     (unsigned)((shown * 1000 + time / 2) / time));
#ifdef BENCH
            snprintf(text + strlen(text), 12, "  %u idle", (unsigned)(idle * 100 / time));
            idle = 0;
#endif
            if (screen_mode != SCREEN_FILL) api->fill_rect(0, 0, 160, 12, 0);
            strip(0, 4, text);
            speed_from = now;
            frames = shown = 0;
        }

        /* Draw fewer frames if the calculator cannot keep up. */
        due += FRAME_US;
        int32_t late = (int32_t)(now * 1000 - due);
        if (turbo) {
            due = now * 1000;
            gb.skip = ++skipped % 4 != 0;
            continue;
        }
        if (late > 200000) due = now * 1000;
        if (late > FRAME_US / 2 && skipped < 3) {
            gb.skip = 1;
            skipped++;
        } else {
            gb.skip = skipped = 0;
        }
        if (late < -1000) api->delay_ms((uint32_t)-late / 1000);
#ifdef BENCH
        idle += api->ticks() - now;
#endif
    }
}

/* ---- List of games ---- */

#define LIST_Y 44
#define LIST_STEP 18

static void explain(const char *a, const char *b)
{
    draw_page("GAME BOY");
    api->draw_text(LIST_X, 48, a, DARK, 1);
    api->draw_text(LIST_X, 66, b, DARK, 1);
    draw_help("", "Any key: exit");
    evo_keys_settle(api, &keys);
    api->wait_key();
}

static const Rom *choose_game(void)
{
    static const Rom *list[ROM_MAX];
    int count = rom_list(list), selected = 0, top = 0, drawn = -1;

    if (!count) {
        explain("No games installed. On your computer, run:", "python3 installer/install.py --game FILE");
        return 0;
    }
    if (count == 1) return list[0];
    for (int i = 0; i < count; i++)
        if (!strncmp(list[i]->id, settings.last, sizeof settings.last)) selected = i;
    draw_page("GAME BOY");
    draw_help("", "2ND: play   CLEAR: exit");
    for (;;) {
        if (drawn != selected) {
            if (selected < top) top = selected;
            if (selected > top + 8) top = selected - 8;
            if (count > 9) {
                char text[12];
                snprintf(text, sizeof text, "%d / %d", selected + 1, count);
                api->fill_rect(240, 8, 80, 16, DARK);
                api->draw_text(308 - (int)api->text_width(text, 1), 12, text, LIGHT, 1);
            }
            api->fill_rect(0, LIST_Y - 4, 320, 9 * LIST_STEP, LIGHT);
            for (int i = 0; i < 9 && top + i < count; i++) {
                int y = LIST_Y + i * LIST_STEP, on = top + i == selected;
                if (on) api->fill_rect(0, y - 4, 320, 16, MIDDLE);
                api->draw_text(LIST_X, y, list[top + i]->title, on ? LIGHT : DARK, 1);
            }
            drawn = selected;
        }
        api->delay_ms(15);
        evo_keys_scan(api, &keys);
        if (keys.quit || evo_key_pressed(&keys, K_CLEAR)) return 0;
        if (evo_key_pressed(&keys, K_2ND) || evo_key_pressed(&keys, K_ENTER)) return list[selected];
        int step = evo_key_pressed(&keys, K_DOWN) - evo_key_pressed(&keys, K_UP);
        selected = (selected + step + count) % count;
    }
}

int main(void)
{
    api = evo_api();
    settings_load();
    screen_mode = settings.screen;
    if (settings.colors >= COLORS_COUNT) settings.colors = COLORS_AUTO;

    rom = choose_game();
    if (!rom) return 0;
    gb.rom = rom_bank;
    gb.line = video_line;
    if (rom_open(rom)) {
        explain("ROM files are missing.", "Install the game again.");
        return 0;
    }
    if (gb_open(&gb)) {
        explain("This cartridge type is not supported.", "");
        return 0;
    }
    if (store_init()) {
        explain("Not enough free RAM.", "Archive or delete some variables.");
        return 0;
    }
    gb_reset(&gb);
    check_title();
    battery_load();
    video_reset();
    memcpy(settings.last, rom->id, sizeof settings.last);
    place_load();
    notify("CLEAR: menu", 0);

    if (play() != 2 && !keep_everything())
        explain("Save failed.", "Unsaved progress is lost.");
    return 0;
}
