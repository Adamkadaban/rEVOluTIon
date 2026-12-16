/* Conway's Game of Life (40x24 torus) */
#include "evo_api.h"
#include "evo_lib.h"

enum { COLS = 40, ROWS = 24, CELL = 8, TOP = 27, STEP_MS = 180 };
/* Physical letter legends; the input API supplies raw keys, not ASCII. */
enum { LEGEND_A = 47, LEGEND_N = 44, LEGEND_C = 31 };
typedef u8 Board[ROWS][COLS];
static Board boards[2];

/* Coordinates passed here are at most one cell beyond either edge. */
static int wrap(int n, int limit) {
    return n < 0 ? limit - 1 : n == limit ? 0 : n;
}

static void step(const Board src, Board dst) {
    for (int y = 0; y < ROWS; ++y) {
        const u8 *above = src[wrap(y - 1, ROWS)], *below = src[wrap(y + 1, ROWS)];
        for (int x = 0; x < COLS; ++x) {
            int l = wrap(x - 1, COLS), r = wrap(x + 1, COLS);
            int n = above[l] + above[x] + above[r] + src[y][l] + src[y][r]
                  + below[l] + below[x] + below[r];
            dst[y][x] = n == 3 || (src[y][x] && n == 2);
        }
    }
}

static void toggle(Board b, int x, int y) { b[y][x] ^= 1; }

static void clear_board(Board b) {
    for (int y = 0; y < ROWS; ++y)
        for (int x = 0; x < COLS; ++x) b[y][x] = 0;
}

static void random_board(Board b, u32 *seed) {
    for (int y = 0; y < ROWS; ++y)
        for (int x = 0; x < COLS; ++x) {
            *seed = *seed * 1664525u + 1013904223u;
            b[y][x] = (*seed >> 30) == 0;
        }
}

#define DEEP evo_rgb(12, 31, 39)
#define FOAM evo_rgb(116, 234, 187)
#define REEF evo_rgb(52, 86, 90)
#define SAND evo_rgb(255, 201, 111)

static void paint_cell(AppAPI *a, const Board b, int x, int y, int cursor) {
    int px = x * CELL, py = TOP + y * CELL;
    fb_fill(a, px, py, CELL, CELL, DEEP);
    if (b[y][x]) fb_fill(a, px + 1, py + 1, 6, 6, FOAM);
    else fb_pixel(a, px + 3, py + 3, REEF);
    if (cursor) fb_frame(a, px, py, CELL, CELL, SAND);
}

static void status(AppAPI *a, int running) {
    fb_fill(a, 222, 0, 98, TOP - 1, DEEP);
    a->draw_text(230, 9, running ? "RUNNING" : "PAUSED", SAND, 1);
}

/* Redraw changed cells and present their enclosing row band. */
static void changes(AppAPI *a, const Board old, const Board now, int cx, int cy) {
    int first = ROWS, last = -1;
    for (int y = 0; y < ROWS; ++y)
        for (int x = 0; x < COLS; ++x)
            if (old[y][x] != now[y][x]) {
                paint_cell(a, now, x, y, x == cx && y == cy);
                if (y < first) first = y;
                last = y;
            }
    if (last >= first) evo_present_rows(a, TOP + first * CELL, (last - first + 1) * CELL);
}

EVO_ENTRY {
    int cur = 0, running = 0, cx = COLS / 2, cy = ROWS / 2;
    u32 last = api->ticks(), seed = last;
    Board *b = &boards[cur];
    clear_board(*b);
    /* Initial glider */
    (*b)[cy-1][cx] = (*b)[cy][cx+1] = 1;
    (*b)[cy+1][cx-1] = (*b)[cy+1][cx] = (*b)[cy+1][cx+1] = 1;
    api->clear(DEEP);
    api->draw_text(5, 5, "GAME OF LIFE", FOAM, 2);
    status(api, running);
    fb_fill(api, 0, TOP - 1, 320, 1, REEF);
    for (int y = 0; y < ROWS; ++y)
        for (int x = 0; x < COLS; ++x) paint_cell(api, *b, x, y, x == cx && y == cy);
    api->draw_text(4, 220, "ARROWS move   ENTER toggle   A run/pause", FOAM, 1);
    api->draw_text(4, 230, "N random   C empty   CLEAR exit", SAND, 1);
    api->present();

    for (;;) {
        int k = running ? api->poll_key() : api->wait_key();
        int ox = cx, oy = cy;
        if (k == K_CLEAR) return 0;
        u32 now = api->ticks();
        switch (k) {
        case LEGEND_A: /* Accept the printed A as well as the Alpha key. */
        case K_ALPHA:
            running = !running;
            last = now;
            status(api, running);
            evo_present_rows(api, 0, TOP - 1);
            break;
        case K_LEFT:  cx = wrap(cx - 1, COLS); break;
        case K_RIGHT: cx = wrap(cx + 1, COLS); break;
        case K_UP:    cy = wrap(cy - 1, ROWS); break;
        case K_DOWN:  cy = wrap(cy + 1, ROWS); break;
        case K_ENTER: toggle(*b, cx, cy); break;
        }
        if (ox != cx || oy != cy || k == K_ENTER) {
            if (ox != cx || oy != cy) paint_cell(api, *b, ox, oy, 0);
            paint_cell(api, *b, cx, cy, 1);
            int first = oy < cy ? oy : cy, last_row = oy > cy ? oy : cy;
            evo_present_rows(api, TOP + first * CELL, (last_row - first + 1) * CELL);
        }
        if (k == LEGEND_C || k == LEGEND_N || (running && now - last >= STEP_MS)) {
            Board *next = &boards[cur ^ 1];
            if (k == LEGEND_C) clear_board(*next);
            else if (k == LEGEND_N) random_board(*next, &seed);
            else step(*b, *next);
            changes(api, *b, *next, cx, cy);
            cur ^= 1;
            b = next;
            last = now;
        }
        if (running && !k) api->delay_ms(10);
    }
}
