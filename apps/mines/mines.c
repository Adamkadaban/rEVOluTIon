/* Minesweeper */
#include "evo_api.h"
#include "evo_lib.h"

#define GW 9
#define GH 9
#define MINES 10
#define CELL 22
#define BX 61
#define BY 24

static u8 mine[81], rev[81], flagd[81];
static int cr, cc;
static int placed, lost, won, flags_used;
static u32 rng_state;
/* Entropy pool mixed across games, key presses, and first reveal. */
static u32 seed_pool;
static u32 game_counter;
static u8 cand[81];

static u32 mix32(u32 z) {
    z ^= z >> 16; z *= 0x7FEB352Du;
    z ^= z >> 15; z *= 0x846CA68Bu;
    z ^= z >> 16;
    return z;
}

static void stir(u32 v) {
    seed_pool = mix32(seed_pool ^ v) + 0x9E3779B9u;
}

/* splitmix32-style generator: Weyl sequence plus a strong output mix. */
static u32 rng_next(void) {
    rng_state += 0x9E3779B9u;
    return mix32(rng_state);
}

/* Unbiased value in [0, n) for 1 <= n <= 128 via rejection sampling. */
static int rng_below(int n) {
    if (n <= 1) return 0;
    u32 mask = 127u;
    while (mask >> 1 >= (u32)(n - 1) && mask > 1u) mask >>= 1;
    for (int tries = 0; tries < 32; tries++) {
        u32 v = (rng_next() >> 8) & mask;
        if (v < (u32)n) return (int)v;
    }
    return (int)(((rng_next() >> 16) * (u32)n) >> 16);
}

static int absi(int v) { return v < 0 ? -v : v; }

static int neighbors_mines(int r, int c) {
    int n = 0;
    for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
        if (!dr && !dc) continue;
        int rr = r + dr, cc_ = c + dc;
        if ((unsigned)rr < 9u && (unsigned)cc_ < 9u && mine[rr*9+cc_]) n++;
    }
    return n;
}

static void reset_game(AppAPI *api) {
    for (int i = 0; i < 81; i++) { mine[i] = 0; rev[i] = 0; flagd[i] = 0; }
    cr = 4; cc = 4; placed = 0; lost = 0; won = 0; flags_used = 0;
    game_counter++;
    stir(api->ticks());
    stir(game_counter * 0x85EBCA6Bu);
}

static void place_mines(AppAPI *api, int safe_r, int safe_c) {
    placed = 1;
    /* First-reveal timing is the main source of variety on hardware. */
    stir(api->ticks());
    stir((u32)(safe_r * 9 + safe_c) ^ (game_counter << 8));
    rng_state = seed_pool;
    int n = 0;
    for (int idx = 0; idx < 81; idx++) {
        int r = idx / 9, c = idx % 9;
        if (absi(r - safe_r) <= 1 && absi(c - safe_c) <= 1) continue;
        cand[n++] = (u8)idx;
    }
    /* Partial Fisher-Yates shuffle. */
    for (int i = 0; i < MINES && i < n; i++) {
        int j = i + rng_below(n - i);
        u8 t = cand[i]; cand[i] = cand[j]; cand[j] = t;
        mine[cand[i]] = 1;
    }
}

static void reveal_cell(AppAPI *api, int r, int c) {
    if (r < 0 || r > 8 || c < 0 || c > 8) return;
    int idx = r*9+c;
    if (flagd[idx] || rev[idx]) return;
    if (!placed) place_mines(api, r, c);
    if (mine[idx]) { lost = 1; rev[idx] = 1; return; }
    u8 stack[81];
    int sp = 0;
    rev[idx] = 1;
    stack[sp++] = (u8)idx;
    while (sp > 0) {
        int cur = stack[--sp];
        int rr = cur / 9, cc_ = cur % 9;
        if (mine[cur]) continue;
        if (neighbors_mines(rr, cc_) == 0) {
            for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
                int nr = rr + dr, nc = cc_ + dc;
                if ((unsigned)nr < 9u && (unsigned)nc < 9u) {
                    int ni = nr*9+nc;
                    if (!rev[ni] && !flagd[ni] && !mine[ni]) {
                        rev[ni] = 1;
                        stack[sp++] = (u8)ni;
                    }
                }
            }
        }
    }
}

static int check_win(void) {
    int opened = 0;
    for (int i = 0; i < 81; i++) if (rev[i] && !mine[i]) opened++;
    return opened == (81 - MINES);
}

static const u16 num_colors[9] = {C_LGRAY,C_BLUE,C_DGREEN,C_RED,C_NAVY,C_BROWN,C_CYAN,C_DARK,C_GRAY};

static void draw_all(AppAPI *api) {
    fb_fill(api, 0, 0, 320, 240, C_CREAM);
    draw_app_header(api, "MINES", C_BLUE);
    api->draw_text(150, 4, "MINES 10", C_ICE, 1);
    api->draw_text(150, 13, "FLAGS", C_ICE, 1);
    draw_int(api, 196, 13, flags_used, C_YELLOW, 1);
    api->draw_text(240, 4, "9X9", C_ICE, 1);

    for (int r = 0; r < 9; r++) for (int c = 0; c < 9; c++) {
        int x = BX + c * CELL, y = BY + r * CELL;
        int idx = r*9+c;
        if (!rev[idx]) {
            fb_fill(api, x, y, CELL, CELL, C_SILVER);
            fb_fill(api, x, y, CELL, 2, C_WHITE);
            fb_fill(api, x, y, 2, CELL, C_WHITE);
            fb_fill(api, x, y + CELL - 2, CELL, 2, C_GRAY);
            fb_fill(api, x + CELL - 2, y, 2, CELL, C_GRAY);
            if (flagd[idx]) {
                fb_fill(api, x + 8, y + 4, 6, 8, C_RED);
                fb_fill(api, x + 6, y + 12, 10, 3, C_DARK);
                fb_fill(api, x + 9, y + 4, 3, 11, C_DARK);
            }
        } else {
            fb_fill(api, x, y, CELL, CELL, C_LGRAY);
            fb_frame(api, x, y, CELL, CELL, C_SILVER);
            if (mine[idx]) {
                fb_fill(api, x + 6, y + 6, 10, 10, C_DARK);
                fb_fill(api, x + 8, y + 3, 6, 16, C_DARK);
                fb_fill(api, x + 3, y + 8, 16, 6, C_DARK);
                if (lost) fb_fill(api, x + 4, y + 4, 14, 14, C_RED);
            } else {
                int n = neighbors_mines(r, c);
                if (n) draw_int_center(api, x + CELL/2, y + 4, n, num_colors[n], 2);
            }
        }
    }

    /* cursor */
    {
        int x = BX + cc * CELL, y = BY + cr * CELL;
        fb_fill(api, x, y, CELL, 2, C_YELLOW);
        fb_fill(api, x, y + CELL - 2, CELL, 2, C_YELLOW);
        fb_fill(api, x, y, 2, CELL, C_YELLOW);
        fb_fill(api, x + CELL - 2, y, 2, CELL, C_YELLOW);
    }

    if (won || lost) {
        api->fill_round(70, 88, 180, 64, C_CREAM);
        fb_frame(api, 70, 88, 180, 64, C_DARK);
        if (won) api->draw_text_center(160, 98, "YOU WIN!", C_DGREEN, 2);
        else api->draw_text_center(160, 98, "BOOM!", C_RED, 2);
        api->draw_text_center(160, 120, "ENTER NEW GAME", C_DARK, 1);
        api->draw_text_center(160, 134, "CLEAR EXIT", C_DARK, 1);
    }
    draw_app_footer(api, "ARROWS MOVE  ENTER REVEAL  F1 FLAG  CLEAR EXIT");
}

EVO_ENTRY {
    reset_game(api);
    for (;;) {
        draw_all(api);
        u16 k = (api->present(), api->wait_key());
        if (k == K_CLEAR) break;
        stir(((u32)k << 16) ^ api->ticks());
        if (won || lost) {
            if (k == K_ENTER || k == K_F2) reset_game(api);
            continue;
        }
        if (k == K_F2) { reset_game(api); continue; }
        if (k == K_UP) { if (cr > 0) cr--; continue; }
        if (k == K_DOWN) { if (cr < 8) cr++; continue; }
        if (k == K_LEFT) { if (cc > 0) cc--; continue; }
        if (k == K_RIGHT) { if (cc < 8) cc++; continue; }
        if (k == K_ENTER) {
            int idx = cr*9+cc;
            if (!rev[idx] && !flagd[idx]) {
                reveal_cell(api, cr, cc);
                if (lost) {
                    for (int i = 0; i < 81; i++) if (mine[i]) rev[i] = 1;
                } else if (check_win()) {
                    won = 1;
                    for (int i = 0; i < 81; i++) if (mine[i]) flagd[i] = 1;
                }
            }
            continue;
        }
        if (k == K_F1 || k == K_2ND) {
            int idx = cr*9+cc;
            if (!rev[idx]) {
                if (flagd[idx]) { flagd[idx] = 0; flags_used--; }
                else if (flags_used < MINES) { flagd[idx] = 1; flags_used++; }
            }
            continue;
        }
    }
    return 0;
}
