/* Blocks */
#include "evo_api.h"
#include "evo_keys.h"
#include "evo_lib.h"

enum {
    COLS = 10,
    VISIBLE = 20,
    HIDDEN = 2,                 /* spawn rows above the visible well */
    ROWS = VISIBLE + HIDDEN,
    KINDS = 7,
    NO_PIECE = 0xff,
    LEVEL_MAX = 20,
    LINES_PER_LEVEL = 8,
    LOCK_MS = 450,              /* grace period once a piece touches down */
    LOCK_RESETS = 12,           /* moves that may extend the grace period */
    REPEAT_DELAY_MS = 170,      /* a held arrow repeats after this long */
    REPEAT_MS = 40,
    SCORE_MAX = 999999999,
};

/* Shapes in their spawn orientation, each cell packed as x | y << 2 inside
 * a square box of BOX[kind] cells. Rotation turns the box about its centre. */
static const u8 SHAPES[KINDS][4] = {
    {0x4, 0x5, 0x6, 0x7},       /* bar:    four in a row */
    {0x0, 0x1, 0x4, 0x5},       /* square */
    {0x1, 0x4, 0x5, 0x6},       /* tee */
    {0x1, 0x2, 0x4, 0x5},       /* step right */
    {0x0, 0x1, 0x5, 0x6},       /* step left */
    {0x0, 0x4, 0x5, 0x6},       /* hook left */
    {0x2, 0x4, 0x5, 0x6},       /* hook right */
};
static const u8 BOX[KINDS] = {4, 2, 3, 3, 3, 3, 3};

/* Kick offsets tried in order after a rotation (dy < 0 is up). The bar is
 * four cells long, so it may need to step two columns off a wall. */
static const s8 KICKS[2][6][2] = {
    {{0,0}, {-1,0}, {1,0}, {0,-1}, {-1,-1}, {1,-1}},
    {{0,0}, {-1,0}, {1,0}, {-2,0}, {2,0}, {0,-1}},
};

/* Points for 1..4 rows cleared at once, multiplied by the level. */
static const u16 ROW_POINTS[5] = {0, 50, 150, 350, 600};

/* Milliseconds per gravity row for levels 1..20. */
static const u16 GRAVITY[LEVEL_MAX] = {
    760, 680, 600, 530, 460, 400, 345, 295, 250, 210,
    175, 145, 120, 100,  85,  72,  62,  54,  48,  42,
};

typedef struct {
    u8 well[ROWS][COLS];        /* 0 empty, else kind+1 */
    u8 bag[KINDS];
    u8 bag_left;
    u8 kind, rot, next;         /* active piece and preview */
    s8 x, y;                    /* box origin of the active piece */
    u8 over, grounded, resets;
    u32 rng;
    u32 score, lines, level, start_level;
    u32 lock_at;
} Game;

static u32 next_random(Game *g) {
    u32 v = g->rng;             /* xorshift32; never seeded with zero */
    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return g->rng = v;
}

static void refill_bag(Game *g) {
    for (int i = 0; i < KINDS; ++i) g->bag[i] = (u8)i;
    for (int i = KINDS - 1; i > 0; --i) {
        int j = (int)(next_random(g) % (u32)(i + 1));
        u8 t = g->bag[i]; g->bag[i] = g->bag[j]; g->bag[j] = t;
    }
    g->bag_left = KINDS;
}

static u8 draw_bag(Game *g) {
    if (!g->bag_left) refill_bag(g);
    return g->bag[--g->bag_left];
}

/* Cell i of a piece in rotation rot (0..3, clockwise quarter turns). */
static void cell(int kind, int rot, int i, int *cx, int *cy) {
    int n = BOX[kind], x = SHAPES[kind][i] & 3, y = SHAPES[kind][i] >> 2;
    for (int r = 0; r < (rot & 3); ++r) {
        int t = x;
        x = n - 1 - y;
        y = t;
    }
    *cx = x; *cy = y;
}

static int fits(const Game *g, int kind, int rot, int x, int y) {
    for (int i = 0; i < 4; ++i) {
        int cx, cy;
        cell(kind, rot, i, &cx, &cy);
        cx += x; cy += y;
        if (cx < 0 || cx >= COLS || cy < 0 || cy >= ROWS) return 0;
        if (g->well[cy][cx]) return 0;
    }
    return 1;
}

static u32 level_for(u32 start, u32 lines) {
    u32 level = start + lines / LINES_PER_LEVEL;
    return level > LEVEL_MAX ? LEVEL_MAX : level;
}

static u32 gravity_ms(u32 level) {
    if (level < 1) level = 1;
    if (level > LEVEL_MAX) level = LEVEL_MAX;
    return GRAVITY[level - 1];
}

static u32 row_award(int rows, u32 level) {
    if (rows < 0 || rows > 4) return 0;
    return (u32)ROW_POINTS[rows] * level;
}

static void add_score(Game *g, u32 points) {
    g->score = points > SCORE_MAX - g->score ? SCORE_MAX : g->score + points;
}

/* Bring the preview piece into play. Returns 0 (and ends the game) if it
 * cannot appear because the spawn area is blocked. */
static int spawn(Game *g) {
    g->kind = g->next;
    g->next = draw_bag(g);
    g->rot = 0;
    g->x = (s8)((COLS - BOX[g->kind]) / 2);
    g->y = 1;
    g->grounded = 0;
    g->resets = 0;
    if (!fits(g, g->kind, 0, g->x, g->y)) {
        g->over = 1;
        return 0;
    }
    return 1;
}

static void new_game(Game *g, u32 start_level, u32 seed) {
    for (int r = 0; r < ROWS; ++r)
        for (int c = 0; c < COLS; ++c) g->well[r][c] = 0;
    g->rng = seed ? seed : 0x9e3779b9u;
    g->bag_left = 0;
    g->score = g->lines = 0;
    g->start_level = start_level < 1 ? 1 : start_level > LEVEL_MAX ? LEVEL_MAX : start_level;
    g->level = g->start_level;
    g->over = 0;
    g->lock_at = 0;
    g->next = draw_bag(g);
    spawn(g);
}

/* Remove every full row, shifting the rows above down. Returns the count. */
static int clear_rows(Game *g) {
    int cleared = 0;
    for (int r = ROWS - 1; r >= 0; ) {
        int full = 1;
        for (int c = 0; c < COLS; ++c) if (!g->well[r][c]) { full = 0; break; }
        if (!full) { --r; continue; }
        for (int y = r; y > 0; --y)
            for (int c = 0; c < COLS; ++c) g->well[y][c] = g->well[y - 1][c];
        for (int c = 0; c < COLS; ++c) g->well[0][c] = 0;
        ++cleared;              /* recheck the same row: it now holds the one above */
    }
    return cleared;
}

/* Fix the active piece in the well, score cleared rows and spawn the next
 * piece. A piece that locks entirely above the visible well ends the game. */
static int lock_piece(Game *g) {
    int visible = 0;
    for (int i = 0; i < 4; ++i) {
        int cx, cy;
        cell(g->kind, g->rot, i, &cx, &cy);
        cx += g->x; cy += g->y;
        g->well[cy][cx] = (u8)(g->kind + 1);
        if (cy >= HIDDEN) visible = 1;
    }
    int rows = clear_rows(g);
    add_score(g, row_award(rows, g->level));
    g->lines += (u32)rows;
    g->level = level_for(g->start_level, g->lines);
    if (!visible) {
        g->over = 1;
        return rows;
    }
    spawn(g);
    return rows;
}

static int shift(Game *g, int dx) {
    if (!fits(g, g->kind, g->rot, g->x + dx, g->y)) return 0;
    g->x = (s8)(g->x + dx);
    return 1;
}

static int fall(Game *g) {
    if (!fits(g, g->kind, g->rot, g->x, g->y + 1)) return 0;
    g->y = (s8)(g->y + 1);
    return 1;
}

/* Rotate by quarter turns (1 clockwise, 3 counter-clockwise), trying each
 * kick offset in turn. The square looks the same in every rotation. */
static int turn(Game *g, int quarters) {
    if (g->kind == 1) return 0;
    int rot = (g->rot + quarters) & 3;
    const s8 (*k)[2] = KICKS[g->kind == 0];
    for (int i = 0; i < 6; ++i) {
        int x = g->x + k[i][0], y = g->y + k[i][1];
        if (fits(g, g->kind, rot, x, y)) {
            g->rot = (u8)rot; g->x = (s8)x; g->y = (s8)y;
            return 1;
        }
    }
    return 0;
}

static int drop_distance(const Game *g) {
    int d = 0;
    while (fits(g, g->kind, g->rot, g->x, g->y + d + 1)) ++d;
    return d;
}

/* Drop straight down (2 points per row) and lock. Returns rows dropped. */
static int hard_drop(Game *g) {
    int d = drop_distance(g);
    g->y = (s8)(g->y + d);
    add_score(g, 2u * (u32)d);
    lock_piece(g);
    return d;
}

#define RGB(r, g, b) ((u16)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

enum {
    CELL = 11,
    WX = 16, WY = 9,            /* top-left of the visible well */
    WW = COLS * CELL, WH = VISIBLE * CELL,
    PX = 150,                   /* left edge of the side panel */
    NX = 234, NY = 40, NW = 76, NH = 60,
};

static const u16 TINT[KINDS] = {
    RGB(236, 110,  90),         /* coral */
    RGB( 70, 170, 190),         /* teal */
    RGB(230, 190,  70),         /* gold */
    RGB(150, 110, 230),         /* violet */
    RGB(100, 205, 140),         /* mint */
    RGB(225, 100, 160),         /* rose */
    RGB(110, 150, 240),         /* sky */
};
#define BACKDROP RGB(20, 24, 38)
#define PIT      RGB(10, 12, 22)
#define DOT      RGB(34, 40, 60)
#define RIM      RGB(90, 110, 160)
#define LABEL    RGB(130, 150, 190)
#define VALUE    RGB(240, 236, 220)
#define ACCENT   RGB(255, 170, 70)

static u16 half(u16 c) { return (u16)((c >> 1) & 0x7BEF); }
static u16 bright(u16 c) { return (u16)(half(c) + 0x7BEF); }

static void block(AppAPI *a, int px, int py, int kind) {
    u16 c = TINT[kind];
    fb_fill(a, px, py, CELL - 1, CELL - 1, c);
    fb_fill(a, px, py, CELL - 1, 1, bright(c));
    fb_fill(a, px, py, 1, CELL - 1, bright(c));
    fb_fill(a, px, py + CELL - 2, CELL - 1, 1, half(c));
    fb_fill(a, px + CELL - 2, py, 1, CELL - 1, half(c));
}

static void outline(AppAPI *a, int px, int py, u16 c) {
    fb_fill(a, px, py, CELL - 1, 1, c);
    fb_fill(a, px, py + CELL - 2, CELL - 1, 1, c);
    fb_fill(a, px, py, 1, CELL - 1, c);
    fb_fill(a, px + CELL - 2, py, 1, CELL - 1, c);
}

static void draw_well(AppAPI *a, const Game *g, int show_piece) {
    fb_fill(a, WX, WY, WW, WH, PIT);
    for (int r = HIDDEN; r < ROWS; ++r) {
        int py = WY + (r - HIDDEN) * CELL;
        for (int c = 0; c < COLS; ++c) {
            int px = WX + c * CELL;
            if (g->well[r][c]) block(a, px, py, g->well[r][c] - 1);
            else fb_fill(a, px + CELL / 2 - 1, py + CELL / 2 - 1, 1, 1, DOT);
        }
    }
    if (!show_piece || g->over) return;
    int ghost = drop_distance(g);
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < 4; ++i) {
            int cx, cy;
            cell(g->kind, g->rot, i, &cx, &cy);
            cx += g->x;
            cy += g->y + (pass ? 0 : ghost);
            if (cy < HIDDEN) continue;
            int px = WX + cx * CELL, py = WY + (cy - HIDDEN) * CELL;
            if (pass) block(a, px, py, g->kind);
            else outline(a, px, py, half(TINT[g->kind]));
        }
    }
}

static void stat(AppAPI *a, int y, const char *label, u32 v) {
    char buf[12];
    a->draw_text(PX, y, label, LABEL, 1);
    a->draw_text(PX, y + 11, evo_itoa((s32)v, buf), VALUE, 1);
}

static void draw_stats(AppAPI *a, const Game *g, u32 best, int show_next) {
    fb_fill(a, PX, 38, NX - PX - 4, 110, BACKDROP);
    stat(a, 40, "SCORE", g->score);
    stat(a, 68, "LINES", g->lines);
    stat(a, 96, "LEVEL", g->level);
    stat(a, 124, "BEST", g->score > best ? g->score : best);

    fb_fill(a, NX, NY, NW, NH, PIT);
    fb_fill(a, NX, NY, NW, 1, RIM);
    fb_fill(a, NX, NY + NH - 1, NW, 1, RIM);
    a->draw_text(NX + 6, NY + 4, "NEXT", LABEL, 1);
    if (!show_next || g->next == NO_PIECE) return;
    int minx = 3, maxx = 0, miny = 3, maxy = 0;
    for (int i = 0; i < 4; ++i) {
        int cx, cy;
        cell(g->next, 0, i, &cx, &cy);
        if (cx < minx) minx = cx;
        if (cx > maxx) maxx = cx;
        if (cy < miny) miny = cy;
        if (cy > maxy) maxy = cy;
    }
    int ox = NX + (NW - (maxx - minx + 1) * CELL) / 2 - minx * CELL;
    int oy = NY + 16 + (NH - 16 - (maxy - miny + 1) * CELL) / 2 - miny * CELL;
    for (int i = 0; i < 4; ++i) {
        int cx, cy;
        cell(g->next, 0, i, &cx, &cy);
        block(a, ox + cx * CELL, oy + cy * CELL, g->next);
    }
}

static void draw_chrome(AppAPI *a) {
    a->clear(BACKDROP);
    fb_fill(a, WX - 3, WY - 3, WW + 6, WH + 6, RIM);
    fb_fill(a, WX - 1, WY - 1, WW + 2, WH + 2, BACKDROP);
    a->draw_text(PX, 12, "BLOCKS", ACCENT, 2);
    a->draw_text(PX, 158, "LEFT RIGHT  move", LABEL, 1);
    a->draw_text(PX, 170, "UP or ALPHA  turn", LABEL, 1);
    a->draw_text(PX, 182, "DOWN  soft drop", LABEL, 1);
    a->draw_text(PX, 194, "2ND  hard drop", LABEL, 1);
    a->draw_text(PX, 206, "ENTER  pause", LABEL, 1);
    a->draw_text(PX, 218, "CLEAR  quit", LABEL, 1);
}

static void frame(AppAPI *a, const Game *g, u32 best, int playing) {
    draw_chrome(a);
    draw_well(a, g, playing);
    draw_stats(a, g, best, playing);
}

static void refresh(AppAPI *a, const Game *g, u32 best) {
    draw_well(a, g, 1);
    draw_stats(a, g, best, 1);
    evo_present_rows(a, WY, WH);
}

static void panel_box(AppAPI *a, int lines) {
    int h = 12 + lines * 12;
    int y = WY + (WH - h) / 2;
    fb_fill(a, WX + 4, y, WW - 8, h, RIM);
    fb_fill(a, WX + 5, y + 1, WW - 10, h - 2, BACKDROP);
}

static void line_at(AppAPI *a, int i, int lines, const char *s, u16 c) {
    int h = 12 + lines * 12;
    int y = WY + (WH - h) / 2 + 7 + i * 12;
    a->draw_text_center(WX + WW / 2, y, s, c, 1);
}

static void join_number(char *out, const char *prefix, u32 v) {
    char digits[12];
    int n = 0;
    while (*prefix) out[n++] = *prefix++;
    for (const char *d = evo_itoa((s32)v, digits); *d; ++d) out[n++] = *d;
    out[n] = 0;
}

enum { QUIT, RESTART, OVER, RESUME };

#define BLOCKS_SAVE_SLOT 0
#define BLOCKS_SAVE_TAG 0x4b434c42u
typedef struct { u32 tag, best, lines; } Save;

typedef struct {
    Game g;
    Save saved;
    EvoKeys keys;
    int side;                   /* arrow that moves the piece: K_LEFT or K_RIGHT */
    u32 side_at, down_at;       /* when the held arrows repeat next */
} State;

static State state;

static u32 best_score(const State *s) { return s->saved.best; }

/* Record a finished or abandoned run. Writes only when a best improves. */
static void commit(AppAPI *a, State *s) {
    int better = 0;
    if (s->g.score > s->saved.best) { s->saved.best = s->g.score; better = 1; }
    if (s->g.lines > s->saved.lines) { s->saved.lines = s->g.lines; better = 1; }
    if (better) {
        s->saved.tag = BLOCKS_SAVE_TAG;
        a->save_write(BLOCKS_SAVE_SLOT, &s->saved, sizeof s->saved);
    }
}

/* Returns 1 to start a game, 0 to leave the app. */
static int title(AppAPI *a, State *s) {
    u32 level = s->g.start_level;
    for (;;) {
        char buf[16];
        frame(a, &s->g, best_score(s), 0);
        panel_box(a, 4);
        line_at(a, 0, 4, "READY", ACCENT);
        join_number(buf, "LEVEL ", level);
        line_at(a, 1, 4, buf, VALUE);
        line_at(a, 2, 4, "LEFT RIGHT set", LABEL);
        line_at(a, 3, 4, "ENTER start", LABEL);
        a->present();
        int k = a->wait_key();
        if (k == K_CLEAR) return 0;
        if (k == K_ENTER || k == K_2ND) { s->g.start_level = level; return 1; }
        if ((k == K_LEFT || k == K_DOWN) && level > 1) --level;
        if ((k == K_RIGHT || k == K_UP) && level < 10) ++level;
    }
}

static int pause(AppAPI *a, State *s) {
    frame(a, &s->g, best_score(s), 0);
    panel_box(a, 4);
    line_at(a, 0, 4, "PAUSED", ACCENT);
    line_at(a, 1, 4, "ENTER resume", LABEL);
    line_at(a, 2, 4, "DEL restart", LABEL);
    line_at(a, 3, 4, "CLEAR quit", LABEL);
    a->present();
    evo_keys_settle(a, &s->keys);
    for (;;) {
        int k = a->wait_key();
        if (k == K_CLEAR) return QUIT;
        if (k == K_ENTER) return RESUME;
        if (k == K_DEL) return RESTART;
    }
}

/* Returns 1 to play again, 0 to leave the app. */
static int game_over(AppAPI *a, State *s, int record) {
    char buf[20];
    frame(a, &s->g, best_score(s), 0);
    panel_box(a, 5);
    line_at(a, 0, 5, "GAME OVER", ACCENT);
    join_number(buf, "SCORE ", s->g.score);
    line_at(a, 1, 5, buf, VALUE);
    line_at(a, 2, 5, record ? "NEW BEST" : "", ACCENT);
    line_at(a, 3, 5, "ENTER again", LABEL);
    line_at(a, 4, 5, "CLEAR quit", LABEL);
    a->present();
    evo_keys_settle(a, &s->keys);
    for (;;) {
        int k = a->wait_key();
        if (k == K_CLEAR) return 0;
        if (k == K_ENTER || k == K_2ND) return 1;
    }
}

/* True when the key goes down, and again and again while it stays down. */
static int repeats(const EvoKeys *keys, int key, u32 now, u32 *next) {
    if (evo_key_pressed(keys, key)) {
        *next = now + REPEAT_DELAY_MS;
        return 1;
    }
    if (!evo_key_held(keys, key) || (s32)(now - *next) < 0) return 0;
    *next = now + REPEAT_MS;
    return 1;
}

/* Of two held arrows, the one pressed last moves the piece. */
static int sideways(State *s, u32 now) {
    int other = s->side == K_LEFT ? K_RIGHT : K_LEFT;
    if (evo_key_pressed(&s->keys, other) || !evo_key_held(&s->keys, s->side)) s->side = other;
    if (!repeats(&s->keys, s->side, now, &s->side_at)) return 0;
    return shift(&s->g, s->side == K_LEFT ? -1 : 1);
}

static int play(AppAPI *a, State *s) {
    Game *g = &s->g;
    const EvoKeys *keys = &s->keys;
    u32 best = best_score(s);
    frame(a, g, best, 1);
    a->present();
    u32 fell = a->ticks();
    s->side = K_LEFT;
    s->side_at = s->down_at = fell + REPEAT_DELAY_MS;
    for (;;) {
        int moved = 0, locked = 0;
        evo_keys_scan(a, &s->keys);
        u32 now = a->ticks();
        if (keys->quit || evo_key_pressed(keys, K_CLEAR)) return QUIT;
        if (evo_key_pressed(keys, K_ENTER)) {
            int r = pause(a, s);
            if (r != RESUME) return r;
            frame(a, g, best, 1);
            a->present();
            fell = a->ticks();
            g->lock_at = fell;
            s->side_at = s->down_at = fell + REPEAT_DELAY_MS;
            continue;
        }
        moved |= sideways(s, now);
        if (evo_key_pressed(keys, K_UP)) moved |= turn(g, 1);
        if (evo_key_pressed(keys, K_ALPHA)) moved |= turn(g, 3);
        if (evo_key_pressed(keys, K_2ND)) {
            hard_drop(g);
            locked = 1;
        } else if (repeats(keys, K_DOWN, now, &s->down_at)) {
            if (fall(g)) {
                add_score(g, 1);
                moved = 1;
                fell = now;
            } else if (evo_key_pressed(keys, K_DOWN)) {
                lock_piece(g);
                locked = 1;
            }
        }
        if (!locked) {
            if (now - fell >= gravity_ms(g->level)) {
                fell = now;
                if (fall(g)) moved = 1;
            }
            if (fits(g, g->kind, g->rot, g->x, g->y + 1)) {
                g->grounded = 0;
            } else if (!g->grounded) {
                g->grounded = 1;
                g->lock_at = now;
            } else if (moved && g->resets < LOCK_RESETS) {
                ++g->resets;
                g->lock_at = now;
            } else if (now - g->lock_at >= LOCK_MS) {
                lock_piece(g);
                locked = 1;
            }
        }
        if (locked) {
            if (g->over) return OVER;
            frame(a, g, best, 1);
            a->present();
            fell = a->ticks();
            s->down_at = fell + REPEAT_DELAY_MS;
        } else if (moved) {
            refresh(a, g, best);
        } else {
            a->delay_ms(8);
        }
    }
}

EVO_ENTRY {
    State *s = &state;
    u32 hour = 0, minute = 0;
    s->saved.tag = BLOCKS_SAVE_TAG;
    s->saved.best = 0;
    s->saved.lines = 0;
    if (api->save_size(BLOCKS_SAVE_SLOT) == sizeof s->saved) {
        Save loaded;
        if (api->save_read(BLOCKS_SAVE_SLOT, &loaded, sizeof loaded) == sizeof loaded &&
            loaded.tag == BLOCKS_SAVE_TAG)
            s->saved = loaded;
    }
    new_game(&s->g, 1, 1);
    s->g.next = NO_PIECE;
    for (;;) {
        if (!title(api, s)) return 0;
        for (;;) {
            api->get_time(&hour, &minute);
            u32 seed = api->ticks() ^ ((hour * 60u + minute) * 2654435761u) ^ s->g.rng;
            new_game(&s->g, s->g.start_level, seed);
            int r = play(api, s);
            u32 before = s->saved.best;
            commit(api, s);
            if (r == QUIT) return 0;
            if (r == RESTART) continue;
            if (!game_over(api, s, s->g.score > before)) return 0;
        }
    }
}
