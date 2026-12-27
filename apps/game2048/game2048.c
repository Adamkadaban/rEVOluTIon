/* 2048. See THIRD_PARTY_NOTICES.md. */
#include "evo_api.h"
#include "evo_lib.h"

#define CELL 42
#define GAP 5
#define BX 68
#define BY 32

/* Two 32768 tiles can merge on a 4x4 board. Do not truncate to u16. */
static int tiles[16];
static int score, game_over;
static u32 rng_state;

#define SAVE_SLOT 2
#define SAVE_TAG 0x38343032u
typedef struct { u32 tag; int best; } Save;
static Save saved, stored;

static void load_best(AppAPI *api) {
    Save loaded;
    if (api->save_size(SAVE_SLOT) == sizeof loaded &&
        api->save_read(SAVE_SLOT, &loaded, sizeof loaded) == sizeof loaded &&
        loaded.tag == SAVE_TAG)
        saved = stored = loaded;
}

/* Called when a game ends or is left, not after every move. */
static void store_best(AppAPI *api) {
    if (saved.best <= stored.best) return;
    saved.tag = SAVE_TAG;
    if (api->save_write(SAVE_SLOT, &saved, sizeof saved) == 0) stored = saved;
}

static const u16 tile_bg[13] = {
    0xC618,0xE71C,0xF7BE,0xFD20,0xFB60,0xF980,0xF900,0xF8C0,
    0xFBE0,0xFFE0,0xFFE0,0xFFE0,0xFFE0
};
static const u16 tile_fg[13] = {
    0x8410,0x2104,0x2104,0x2104,0x2104,0xFFFF,0xFFFF,0xFFFF,
    0x2104,0x2104,0x2104,0x2104,0x2104
};

static u32 rng_next(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 16;
}

static int expo(int v) {
    int e = 0;
    while (v > 1 && e < 12) { v >>= 1; e++; }
    return e > 12 ? 12 : e;
}

static void spawn_tile(void) {
    int empty[16], n = 0;
    for (int i = 0; i < 16; i++) if (tiles[i] == 0) empty[n++] = i;
    if (!n) return;
    int idx = empty[rng_next() % (u32)n];
    tiles[idx] = (rng_next() % 10 == 0) ? 4 : 2;
}

static void reset_game(AppAPI *api) {
    for (int i = 0; i < 16; i++) tiles[i] = 0;
    score = 0; game_over = 0; rng_state ^= api->ticks() * 2654435761u;
    spawn_tile(); spawn_tile();
}

static int slide_line(int *line, int *gain) {
    int t[4]; int n = 0;
    for (int i = 0; i < 4; i++) if (line[i]) t[n++] = line[i];
    for (int i = 0; i < n - 1; i++) {
        if (t[i] == t[i+1]) {
            t[i] *= 2;
            *gain += t[i];
            for (int j = i + 1; j < n - 1; j++) t[j] = t[j+1];
            n--;
        }
    }
    while (n < 4) t[n++] = 0;
    int changed = 0;
    for (int i = 0; i < 4; i++) {
        if (line[i] != t[i]) changed = 1;
        line[i] = t[i];
    }
    return changed;
}

static int can_move(void) {
    for (int i = 0; i < 16; i++) {
        if (tiles[i] == 0) return 1;
        int r = i / 4, c = i % 4;
        if (c < 3 && tiles[i] == tiles[i+1]) return 1;
        if (r < 3 && tiles[i] == tiles[i+4]) return 1;
    }
    return 0;
}

static void do_move(int dir) {
    /* dir: 0 left, 1 right, 2 up, 3 down */
    int changed = 0, gain = 0;
    for (int k = 0; k < 4; k++) {
        int line[4];
        int idx[4];
        for (int i = 0; i < 4; i++) {
            int r, c;
            if (dir == 0) { r = k; c = i; }
            else if (dir == 1) { r = k; c = 3 - i; }
            else if (dir == 2) { r = i; c = k; }
            else { r = 3 - i; c = k; }
            idx[i] = r * 4 + c;
            line[i] = tiles[idx[i]];
        }
        if (slide_line(line, &gain)) changed = 1;
        for (int i = 0; i < 4; i++) tiles[idx[i]] = line[i];
    }
    if (changed) {
        score += gain;
        if (score > saved.best) saved.best = score;
        spawn_tile();
        if (!can_move()) game_over = 1;
    }
}

static void draw_tile(AppAPI *api, int r, int c, int v) {
    int x = BX + c * (CELL + GAP), y = BY + r * (CELL + GAP);
    int e = expo(v);
    api->fill_round(x, y, CELL, CELL, tile_bg[e]);
    if (v) {
        int scale = (v >= 1000) ? 1 : 2;
        draw_int_center(api, x + CELL/2, y + (CELL - 7*scale)/2, v, tile_fg[e], scale);
    }
}

static void draw_all(AppAPI *api) {
    fb_fill(api, 0, 0, 320, 240, C_CREAM);
    draw_app_header(api, "2048", C_BLUE);
    api->draw_text(168, 3, "SCORE", C_ICE, 1);
    draw_int(api, 236, 3, score, C_YELLOW, 1);
    api->draw_text(168, 12, "BEST", C_ICE, 1);
    draw_int(api, 236, 12, saved.best, C_YELLOW, 1);

    api->fill_round(BX - 5, BY - 5, 4*CELL + 3*GAP + 10, 4*CELL + 3*GAP + 10, C_DARK);
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++)
        draw_tile(api, r, c, tiles[r*4+c]);

    if (game_over) {
        api->fill_round(74, 86, 172, 68, C_CREAM);
        fb_frame(api, 74, 86, 172, 68, C_DARK);
        api->draw_text_center(160, 96, "GAME OVER", C_RED, 2);
        api->draw_text_center(160, 116, "ENTER RETRY", C_DARK, 1);
        api->draw_text_center(160, 132, "CLEAR EXIT", C_DARK, 1);
    }
    draw_app_footer(api, "ARROWS SLIDE   ENTER RESTART   CLEAR EXIT");
}

EVO_ENTRY {
    load_best(api);
    reset_game(api);
    for (;;) {
        draw_all(api);
        api->present();
        if (game_over) store_best(api);
        u16 k = api->wait_key();
        if (k == K_CLEAR) break;
        if (k == K_F2 || k == K_ENTER) { store_best(api); reset_game(api); continue; }
        if (game_over) continue;
        if (k == K_LEFT) do_move(0);
        else if (k == K_RIGHT) do_move(1);
        else if (k == K_UP) do_move(2);
        else if (k == K_DOWN) do_move(3);
    }
    store_best(api);
    return 0;
}
