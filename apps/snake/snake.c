/* Snake */
#include "evo_api.h"
#include "evo_keys.h"
#include "evo_lib.h"

enum {
    COLS = 30,
    ROWS = 19,
    CELLS = COLS * ROWS,
    NO_CELL = 0xffff,
    START_LEN = 4,
    START_X = 8,
    START_Y = 9,
    FIRST_FOOD_AHEAD = 6,       /* the opening food sits straight ahead */
    QUEUE = 2,                  /* buffered turns between steps */
    GEM_EVERY = 5,              /* a gem appears after every fifth food */
    GEM_STEPS = 45,             /* steps a gem stays on the board */
    GEM_POINTS = 5,
    GEM_GROW = 2,
    SPEED_MIN = 1,
    SPEED_MAX = 5,
    SPEED_DEFAULT = 3,
    STEP_FLOOR_MS = 55,
    DASH_MS = 50,               /* step time while a direction is held */
    DASH_DELAY_MS = 200,        /* a turn becomes a dash when held this long */
    SCORE_MAX = 999999,
};

enum { D_UP, D_RIGHT, D_DOWN, D_LEFT };
enum { ST_MOVE, ST_FOOD, ST_GEM, ST_DEAD, ST_FULL };
enum { STEER_NONE, STEER_TURN, STEER_DASH };

typedef struct {
    u16 body[CELLS];            /* ring buffer, body[head] is the head */
    u8 occ[(CELLS + 7) / 8];    /* occupancy bitmap of snake cells */
    u16 head, len, grow;
    u16 food, gem, vacated;
    u8 dir, nq, queue[QUEUE];
    u8 gem_left, walls, speed, over;
    u32 score, eaten, rng;
} Game;

static const s8 STEP_DX[4] = { 0, 1, 0, -1 };
static const s8 STEP_DY[4] = { -1, 0, 1, 0 };
static const u8 BASE_MS[SPEED_MAX] = { 200, 160, 125, 95, 72 };

static int occupied(const Game *g, int c) { return (g->occ[c >> 3] >> (c & 7)) & 1; }
static void set_occ(Game *g, int c) { g->occ[c >> 3] |= (u8)(1u << (c & 7)); }
static void clr_occ(Game *g, int c) { g->occ[c >> 3] &= (u8)~(1u << (c & 7)); }

static int ring(int i) { return i < 0 ? i + CELLS : i >= CELLS ? i - CELLS : i; }
static int tail_index(const Game *g) { return ring(g->head - g->len + 1); }

static u32 rand_next(Game *g) {
    u32 x = g->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->rng = x;
}

/* A uniformly chosen cell that holds no snake, food or gem. */
static int free_cell(Game *g) {
    int spare = CELLS - g->len - (g->food != NO_CELL) - (g->gem != NO_CELL);
    if (spare <= 0) return NO_CELL;
    int pick = (int)(rand_next(g) % (u32)spare);
    for (int c = 0; c < CELLS; ++c) {
        if (occupied(g, c) || c == g->food || c == g->gem) continue;
        if (!pick--) return c;
    }
    return NO_CELL;
}

static void new_game(Game *g, int speed, int walls, u32 seed) {
    for (int i = 0; i < (int)sizeof g->occ; ++i) g->occ[i] = 0;
    g->len = 0;
    g->head = CELLS - 1;
    for (int i = START_LEN - 1; i >= 0; --i) {
        g->head = (u16)ring(g->head + 1);
        g->body[g->head] = (u16)(START_Y * COLS + START_X - i);
        set_occ(g, g->body[g->head]);
        ++g->len;
    }
    g->grow = 0;
    g->dir = D_RIGHT;
    g->nq = 0;
    g->food = START_Y * COLS + START_X + FIRST_FOOD_AHEAD;
    g->gem = NO_CELL;
    g->gem_left = 0;
    g->vacated = NO_CELL;
    g->walls = (u8)(walls != 0);
    g->speed = (u8)(speed < SPEED_MIN ? SPEED_MIN : speed > SPEED_MAX ? SPEED_MAX : speed);
    g->over = 0;
    g->score = 0;
    g->eaten = 0;
    g->rng = seed ? seed : 0x2545f491u;
}

/* Buffer a turn. Reversal into the neck is refused; pressing the heading
 * the snake will already take asks for a dash instead. */
static int steer(Game *g, int d) {
    int last = g->nq ? g->queue[g->nq - 1] : g->dir;
    if (d == last) return g->nq ? STEER_NONE : STEER_DASH;
    if (d == ((last + 2) & 3) || g->nq >= QUEUE) return STEER_NONE;
    g->queue[g->nq++] = (u8)d;
    return STEER_TURN;
}

static u32 step_ms(const Game *g) {
    u32 ms = BASE_MS[g->speed - 1];
    u32 faster = (g->eaten / 4u) * 3u;
    return ms > faster + STEP_FLOOR_MS ? ms - faster : STEP_FLOOR_MS;
}

static void add_score(Game *g, u32 n) {
    g->score = g->score + n > SCORE_MAX ? SCORE_MAX : g->score + n;
}

/* Advance one cell. The tail leaves before the head arrives, so chasing
 * your own tail is legal unless the snake is growing this step. */
static int step(Game *g) {
    int result = ST_MOVE;
    g->vacated = NO_CELL;
    if (g->over) return ST_DEAD;
    if (g->nq) {
        g->dir = g->queue[0];
        g->queue[0] = g->queue[1];
        --g->nq;
    }
    int at = g->body[g->head];
    int x = at % COLS + STEP_DX[g->dir];
    int y = at / COLS + STEP_DY[g->dir];
    if (x < 0 || x >= COLS || y < 0 || y >= ROWS) {
        if (g->walls) { g->over = 1; return ST_DEAD; }
        x = x < 0 ? COLS - 1 : x >= COLS ? 0 : x;
        y = y < 0 ? ROWS - 1 : y >= ROWS ? 0 : y;
    }
    int to = y * COLS + x;
    if (to == g->food) { g->grow += 1; result = ST_FOOD; }
    else if (to == g->gem) { g->grow += GEM_GROW; result = ST_GEM; }
    if (g->grow) {
        --g->grow;
    } else {
        int t = tail_index(g);
        g->vacated = g->body[t];
        clr_occ(g, g->vacated);
        --g->len;
    }
    if (occupied(g, to)) {
        if (g->vacated != NO_CELL) {
            set_occ(g, g->vacated);
            ++g->len;
            g->vacated = NO_CELL;
        }
        g->over = 1;
        return ST_DEAD;
    }
    g->head = (u16)ring(g->head + 1);
    g->body[g->head] = (u16)to;
    set_occ(g, to);
    ++g->len;
    if (result == ST_FOOD) {
        add_score(g, 1);
        ++g->eaten;
        g->food = NO_CELL;
        if (g->gem == NO_CELL && g->eaten % GEM_EVERY == 0) {
            g->gem = (u16)free_cell(g);
            g->gem_left = g->gem == NO_CELL ? 0 : GEM_STEPS;
        }
    } else if (result == ST_GEM) {
        add_score(g, GEM_POINTS);
        g->gem = NO_CELL;
        g->gem_left = 0;
    } else if (g->gem != NO_CELL && !--g->gem_left) {
        g->gem = NO_CELL;
    }
    if (g->food == NO_CELL) g->food = (u16)free_cell(g);
    if (g->len >= CELLS) { g->over = 1; return ST_FULL; }
    return result;
}

#define RGB(r, g, b) ((u16)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define INK       RGB(14, 18, 30)
#define BAR       RGB(30, 40, 62)
#define TILE_A    RGB(24, 32, 50)
#define TILE_B    RGB(28, 38, 58)
#define RIM_SOLID RGB(236, 150, 72)
#define RIM_WRAP  RGB(70, 170, 190)
#define SCALE_A   RGB(86, 204, 142)
#define SCALE_B   RGB(64, 178, 124)
#define CROWN     RGB(196, 250, 120)
#define EYE       RGB(16, 30, 26)
#define BERRY     RGB(250, 92, 84)
#define LEAF      RGB(120, 220, 96)
#define GEM       RGB(255, 212, 70)
#define TEXT      RGB(222, 232, 244)
#define DIM       RGB(130, 146, 172)
#define ACCENT    RGB(255, 196, 84)
#define PANEL     RGB(40, 52, 80)

enum {
    CELL = 10,
    FX = 10, FY = 28,           /* field origin */
    FW = COLS * CELL, FH = ROWS * CELL,
    HUD_H = 23,
    FOOT_Y = 222,
};

#define SNAKE_SAVE_SLOT 3
#define SNAKE_SAVE_TAG 0x454b414eu
typedef struct { u32 tag, best; } Save;

typedef struct {
    Game g;
    Save saved;
    EvoKeys keys;
    int speed, walls;
    int lo, hi;                 /* dirty field rows awaiting present */
} App;

static App app;

static void text(AppAPI *a, int x, int y, const char *s, u16 c, int scale) {
    a->draw_text(x, y, s, c, scale);
}
static void center(AppAPI *a, int y, const char *s, u16 c, int scale) {
    a->draw_text_center(160, y, s, c, scale);
}

/* Copy prefix then a decimal value into out (24 bytes). */
static const char *label(char out[24], const char *prefix, u32 v) {
    char num[12];
    int n = 0;
    while (prefix[n] && n < 11) { out[n] = prefix[n]; ++n; }
    evo_itoa((s32)v, num);
    for (int i = 0; num[i] && n < 23; ++i) out[n++] = num[i];
    out[n] = 0;
    return out;
}

static void footer(AppAPI *a, const char *hint) {
    fb_fill(a, 0, FOOT_Y, 320, 240 - FOOT_Y, BAR);
    center(a, FOOT_Y + 5, hint, DIM, 1);
}

static void hud(AppAPI *a, const Game *g) {
    char buf[24];
    fb_fill(a, 0, 0, 320, HUD_H, BAR);
    text(a, 8, 4, "SNAKE", CROWN, 2);
    text(a, 100, 8, label(buf, "SCORE ", g->score), TEXT, 1);
    text(a, 206, 8, label(buf, "BEST ", app.saved.best), ACCENT, 1);
    for (int i = 0; i < g->speed; ++i)
        fb_fill(a, 292 + i * 5, 14 - i * 2, 4, 2 + i * 2, DIM);
    if (g->gem != NO_CELL)
        fb_fill(a, 100, 19, (g->gem_left * 190) / GEM_STEPS, 2, GEM);
}

static void mark(int y, int h) {
    if (y < app.lo) app.lo = y;
    if (y + h > app.hi) app.hi = y + h;
}

static void tile(AppAPI *a, int c) {
    int cx = c % COLS, cy = c / COLS;
    int x = FX + cx * CELL, y = FY + cy * CELL;
    fb_fill(a, x, y, CELL, CELL, ((cx + cy) & 1) ? TILE_B : TILE_A);
    mark(y, CELL);
}

static void berry(AppAPI *a, int x, int y) {
    a->fill_round(x + 1, y + 2, 8, 8, BERRY);
    fb_fill(a, x + 5, y, 2, 3, LEAF);
    fb_fill(a, x + 3, y + 4, 2, 2, RGB(255, 190, 180));
}

static void gem(AppAPI *a, int x, int y) {
    for (int r = 0; r < 4; ++r) {
        int w = 2 + r * 2;
        fb_fill(a, x + 5 - w / 2, y + 1 + r, w, 1, GEM);
        fb_fill(a, x + 5 - w / 2, y + 8 - r, w, 1, GEM);
    }
    fb_pixel(a, x + 4, y + 3, C_WHITE);
}

/* Redraw a cell that holds no snake: floor plus any food or gem. */
static void floor_cell(AppAPI *a, const Game *g, int c) {
    if (c == NO_CELL || occupied(g, c)) return;
    tile(a, c);
    int x = FX + (c % COLS) * CELL, y = FY + (c / COLS) * CELL;
    if (c == g->food) berry(a, x, y);
    else if (c == g->gem) gem(a, x, y);
}

/* Direction from cell p to an adjacent cell q, allowing edge wrap. */
static int toward(int p, int q) {
    int dx = q % COLS - p % COLS, dy = q / COLS - p / COLS;
    if (dx == 1 || dx == 1 - COLS) return D_RIGHT;
    if (dx == -1 || dx == COLS - 1) return D_LEFT;
    if (dy == 1 || dy == 1 - ROWS) return D_DOWN;
    return D_UP;
}

static void bridge(AppAPI *a, int x, int y, int d, u16 c) {
    if (d == D_RIGHT) fb_fill(a, x + 9, y + 1, 1, 8, c);
    else if (d == D_LEFT) fb_fill(a, x, y + 1, 1, 8, c);
    else if (d == D_DOWN) fb_fill(a, x + 1, y + 9, 8, 1, c);
    else fb_fill(a, x + 1, y, 8, 1, c);
}

/* Draw the segment at ring index i with joins to its neighbours. */
static void segment(AppAPI *a, const Game *g, int i) {
    int c = g->body[i], cx = c % COLS, cy = c / COLS;
    int x = FX + cx * CELL, y = FY + cy * CELL;
    int is_head = i == g->head, is_tail = i == tail_index(g);
    u16 col = is_head ? CROWN : ((cx + cy) & 1) ? SCALE_B : SCALE_A;
    tile(a, c);
    fb_fill(a, x + 1, y + 1, 8, 8, col);
    if (!is_tail) bridge(a, x, y, toward(c, g->body[ring(i - 1)]), col);
    if (!is_head) {
        bridge(a, x, y, toward(c, g->body[ring(i + 1)]), col);
        return;
    }
    int d = g->dir;
    int ex = d == D_LEFT ? 2 : d == D_RIGHT ? 6 : 2;
    int ey = d == D_UP ? 2 : d == D_DOWN ? 6 : 2;
    int sx = (d == D_UP || d == D_DOWN) ? 4 : 0;
    int sy = (d == D_LEFT || d == D_RIGHT) ? 4 : 0;
    fb_fill(a, x + ex, y + ey, 2, 2, EYE);
    fb_fill(a, x + ex + sx, y + ey + sy, 2, 2, EYE);
}

static void rim(AppAPI *a, int walls) {
    u16 c = walls ? RIM_SOLID : RIM_WRAP;
    fb_fill(a, FX - 3, FY - 3, FW + 6, FH + 6, INK);
    if (walls) {
        fb_frame(a, FX - 2, FY - 2, FW + 4, FH + 4, c);
        fb_frame(a, FX - 1, FY - 1, FW + 2, FH + 2, c);
        return;
    }
    for (int x = 0; x < FW; x += 2 * CELL) {
        fb_fill(a, FX + x, FY - 2, CELL, 2, c);
        fb_fill(a, FX + x, FY + FH, CELL, 2, c);
    }
    for (int y = 0; y < FH; y += 2 * CELL) {
        fb_fill(a, FX - 2, FY + y, 2, CELL, c);
        fb_fill(a, FX + FW, FY + y, 2, CELL, c);
    }
}

static void draw_board(AppAPI *a, const Game *g) {
    fb_fill(a, 0, 0, 320, 240, INK);
    hud(a, g);
    rim(a, g->walls);
    for (int c = 0; c < CELLS; ++c) floor_cell(a, g, c);
    for (int k = 0, i = tail_index(g); k < g->len; ++k, i = ring(i + 1))
        segment(a, g, i);
    footer(a, "ARROWS STEER  ENTER PAUSE  CLEAR EXIT");
}

/* Publish the HUD and the band of field rows touched since last time. */
static void flush(AppAPI *a, int with_hud) {
    if (a->api_version < 4u || !a->present_rows) {
        a->present();
    } else {
        if (with_hud) a->present_rows(0, HUD_H);
        if (app.hi > app.lo) a->present_rows((u32)app.lo, (u32)(app.hi - app.lo));
    }
    app.lo = 240;
    app.hi = 0;
}

static void panel(AppAPI *a, int y, int h) {
    a->fill_round(50, y, 220, h, RIM_WRAP);
    a->fill_round(52, y + 2, 216, h - 4, PANEL);
}

enum { R_QUIT, R_OVER, R_MENU, R_AGAIN, R_PLAY };

static void commit(AppAPI *a) {
    if (app.g.score <= app.saved.best) return;
    app.saved.best = app.g.score;
    app.saved.tag = SNAKE_SAVE_TAG;
    a->save_write(SNAKE_SAVE_SLOT, &app.saved, sizeof app.saved);
}

static void title_art(AppAPI *a) {
    static const u8 wave[11] = { 4, 2, 1, 0, 0, 1, 3, 5, 6, 6, 5 };
    for (int i = 0; i < 11; ++i) {
        int x = 92 + i * CELL, y = 56 + wave[i];
        fb_fill(a, x, y, CELL, 8, i == 10 ? CROWN : (i & 1) ? SCALE_B : SCALE_A);
    }
    fb_fill(a, 92 + 10 * CELL + 6, 58 + wave[10], 2, 2, EYE);
    berry(a, 92 + 13 * CELL, 56);
}

static void draw_title(AppAPI *a, int row) {
    char buf[24];
    fb_fill(a, 0, 0, 320, 240, INK);
    center(a, 18, "SNAKE", RGB(30, 70, 60), 4);
    center(a, 16, "SNAKE", CROWN, 4);
    title_art(a);
    center(a, 80, label(buf, "BEST ", app.saved.best), ACCENT, 2);
    panel(a, 106, 64);
    u16 c0 = row == 0 ? TEXT : DIM, c1 = row == 1 ? TEXT : DIM;
    fb_fill(a, 62, row ? 145 : 117, 4, 10, ACCENT);
    text(a, 74, 118, "SPEED", c0, 1);
    for (int i = 0; i < SPEED_MAX; ++i) {
        int x = 160 + i * 16;
        if (i < app.speed) fb_fill(a, x, 117, 12, 10, row == 0 ? ACCENT : SCALE_B);
        else fb_frame(a, x, 117, 12, 10, DIM);
    }
    text(a, 74, 146, "EDGES", c1, 1);
    text(a, 160, 146, app.walls ? "SOLID WALLS" : "WRAP AROUND", row == 1 ? ACCENT : c1, 1);
    center(a, 180, "UP DOWN PICK   LEFT RIGHT CHANGE", DIM, 1);
    center(a, 196, "HOLD A DIRECTION TO DASH", DIM, 1);
    footer(a, "ENTER OR 2ND PLAY   CLEAR EXIT");
    a->present();
}

static int title(AppAPI *a) {
    int row = 0;
    for (;;) {
        draw_title(a, row);
        int k = a->wait_key();
        if (k == K_CLEAR) return R_QUIT;
        if (k == K_ENTER || k == K_2ND) return R_PLAY;
        if (k == K_UP || k == K_DOWN) row ^= 1;
        else if (k == K_LEFT || k == K_RIGHT) {
            int up = k == K_RIGHT ? 1 : -1;
            if (row) app.walls ^= 1;
            else app.speed = app.speed + up < SPEED_MIN ? SPEED_MAX
                           : app.speed + up > SPEED_MAX ? SPEED_MIN : app.speed + up;
        }
    }
}

static int pause_menu(AppAPI *a) {
    panel(a, 84, 60);
    center(a, 96, "PAUSED", ACCENT, 2);
    center(a, 124, "ENTER RESUME  CLEAR EXIT", TEXT, 1);
    a->present();
    evo_keys_settle(a, &app.keys);
    for (;;) {
        int k = a->wait_key();
        if (k == K_CLEAR) return R_QUIT;
        if (k == K_ENTER) return R_PLAY;
    }
}

static int game_over(AppAPI *a, int full, u32 before) {
    char buf[24];
    commit(a);
    hud(a, &app.g);
    panel(a, 70, 92);
    center(a, 82, full ? "BOARD FULL" : "GAME OVER", full ? GEM : BERRY, 2);
    center(a, 108, label(buf, "SCORE ", app.g.score), TEXT, 1);
    if (app.g.score > before) center(a, 122, "NEW BEST", ACCENT, 1);
    else center(a, 122, label(buf, "BEST ", app.saved.best), DIM, 1);
    center(a, 136, label(buf, "LENGTH ", app.g.len), DIM, 1);
    footer(a, "ENTER OR 2ND AGAIN  MODE MENU  CLEAR EXIT");
    a->present();
    evo_keys_settle(a, &app.keys);
    for (;;) {
        int k = a->wait_key();
        if (k == K_CLEAR) return R_QUIT;
        if (k == K_ENTER || k == K_2ND) return R_AGAIN;
        if (k == K_MODE || k == K_DEL) return R_MENU;
    }
}

static const u8 ARROW[4] = {
    [D_UP] = K_UP, [D_RIGHT] = K_RIGHT, [D_DOWN] = K_DOWN, [D_LEFT] = K_LEFT
};

static int play(AppAPI *a) {
    Game *g = &app.g;
    draw_board(a, g);
    a->present();
    app.lo = 240; app.hi = 0;
    const EvoKeys *keys = &app.keys;
    u32 last = a->ticks(), dash_at = last + DASH_DELAY_MS;
    for (;;) {
        evo_keys_scan(a, &app.keys);
        u32 now = a->ticks();
        if (keys->quit || evo_key_pressed(keys, K_CLEAR)) return R_QUIT;
        if (evo_key_pressed(keys, K_ENTER)) {
            if (pause_menu(a) == R_QUIT) return R_QUIT;
            draw_board(a, g);
            a->present();
            last = a->ticks();
            dash_at = last + DASH_DELAY_MS;
            continue;
        }
        for (int d = 0; d < 4; ++d) {
            if (!evo_key_pressed(keys, ARROW[d])) continue;
            int did = steer(g, d);
            if (did != STEER_NONE) dash_at = did == STEER_DASH ? now : now + DASH_DELAY_MS;
        }
        u32 wait = step_ms(g);
        int dash = !g->nq && evo_key_held(keys, ARROW[g->dir]) && (s32)(now - dash_at) >= 0;
        if (dash && wait > DASH_MS) wait = DASH_MS;
        u32 gone = now - last;
        if (gone < wait) {
            a->delay_ms(wait - gone < 8 ? wait - gone : 8);
            continue;
        }
        last = gone < 2 * wait ? last + wait : now;
        int neck = g->head, old_gem = g->gem;
        u32 old_score = g->score;
        int r = step(g);
        if (r == ST_DEAD) return R_OVER;
        floor_cell(a, g, g->vacated);
        floor_cell(a, g, old_gem);
        segment(a, g, tail_index(g));
        segment(a, g, neck);
        segment(a, g, g->head);
        floor_cell(a, g, g->food);
        floor_cell(a, g, g->gem);
        int hud_dirty = g->score != old_score || old_gem != NO_CELL || g->gem != NO_CELL;
        if (hud_dirty) hud(a, g);
        flush(a, hud_dirty);
        if (r == ST_FULL) return R_OVER;
    }
}

EVO_ENTRY {
    u32 hour = 0, minute = 0;
    app.saved.tag = SNAKE_SAVE_TAG;
    app.saved.best = 0;
    if (api->save_size(SNAKE_SAVE_SLOT) == sizeof app.saved) {
        Save loaded;
        if (api->save_read(SNAKE_SAVE_SLOT, &loaded, sizeof loaded) == sizeof loaded &&
            loaded.tag == SNAKE_SAVE_TAG)
            app.saved = loaded;
    }
    app.speed = SPEED_DEFAULT;
    app.walls = 1;
    app.g.rng = 0;
    int r = title(api);
    while (r != R_QUIT) {
        api->get_time(&hour, &minute);
        u32 seed = api->ticks() ^ ((hour * 60u + minute) * 2654435761u) ^ app.g.rng;
        new_game(&app.g, app.speed, app.walls, seed);
        u32 before = app.saved.best;
        r = play(api);
        if (r == R_OVER) r = game_over(api, app.g.len >= CELLS, before);
        if (r == R_MENU) r = title(api);
    }
    commit(api);
    return 0;
}
