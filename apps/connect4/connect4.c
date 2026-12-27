/* Connect 4 */
#include "evo_api.h"
#include "evo_lib.h"

enum { COLS = 7, ROWS = 6, CELLS = COLS * ROWS };
enum { EMPTY, HUMAN, CPU, DRAW };
enum { EASY, MEDIUM, HARD, LEVELS };
typedef struct {
    u8 disc[COLS][ROWS]; /* row zero is the floor */
    u8 height[COLS], count, result;
} Rack;

static u32 rng = 1;

static u32 random_below(u32 n) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (rng >> 8) % n;
}

static void reset(Rack *b) {
    for (int c = 0; c < COLS; ++c) {
        b->height[c] = 0;
        for (int r = 0; r < ROWS; ++r) b->disc[c][r] = EMPTY;
    }
    b->count = b->result = 0;
}

/* Length of the longest uninterrupted line through an occupied socket. */
static int streak(const Rack *b, int c, int r) {
    static const s8 dir[4][2] = {{1,0}, {0,1}, {1,1}, {1,-1}};
    int best = 1;
    for (int d = 0; d < 4; ++d) {
        int n = 1;
        for (int sign = -1; sign <= 1; sign += 2) {
            int dx = sign * dir[d][0], dy = sign * dir[d][1];
            int x = c + dx, y = r + dy;
            while ((unsigned)x < COLS && (unsigned)y < ROWS &&
                   b->disc[x][y] == b->disc[c][r]) {
                ++n; x += dx; y += dy;
            }
        }
        if (n > best) best = n;
    }
    return best;
}

/* Returns landing row, or -1 without touching the rack. */
static int drop(Rack *b, int c, int who) {
    if ((unsigned)c >= COLS || b->height[c] == ROWS || b->result ||
        (who != HUMAN && who != CPU)) return -1;
    int r = b->height[c]++;
    b->disc[c][r] = (u8)who;
    ++b->count;
    if (streak(b, c, r) >= 4) b->result = (u8)who;
    else if (b->count == CELLS) b->result = DRAW;
    return r;
}

/* The computer's search. A board is two 49-bit sets: seven bits for each column, the
 * lowest one at the floor and the highest always empty. */
typedef unsigned long long Bits;
#define BIT(c, r) ((Bits)1 << ((c) * 7 + (r)))
#define FLOOR (BIT(0,0) | BIT(1,0) | BIT(2,0) | BIT(3,0) | BIT(4,0) | BIT(5,0) | BIT(6,0))
#define BOARD (FLOOR * 63)
#define COLUMN(c) (BIT(c, 0) * 63)

enum { WIN = 64, TABLE = 4096, THINK_MS = 900, MAX_DEPTH = CELLS };
typedef struct { u32 key, more; s8 score; u8 depth, bound, move; } Known;
enum { EXACT, LOWER, UPPER };

static Known table[TABLE];
static AppAPI *clock;
static u32 started, limit, nodes;
static int stopped;
static const u8 ORDER[COLS] = {3, 2, 4, 1, 5, 0, 6};

/* Free sockets that complete four for the side with the discs `own`. */
static Bits winning(Bits own, Bits all) {
    Bits found = (own << 1) & (own << 2) & (own << 3);
    for (int step = 6; step <= 8; ++step) {
        Bits pair = (own << step) & (own << 2 * step);
        found |= pair & (own << 3 * step);
        found |= pair & (own >> step);
        pair = (own >> step) & (own >> 2 * step);
        found |= pair & (own << step);
        found |= pair & (own >> 3 * step);
    }
    return found & (BOARD ^ all);
}

static int bits(Bits b) {
    int n = 0;
    for (; b; b &= b - 1) ++n;
    return n;
}

/* Chances to win later, and discs near the middle. */
static int judge(Bits own, Bits all) {
    Bits other = own ^ all;
    int score = 4 * (bits(winning(own, all)) - bits(winning(other, all))) +
                2 * (bits(own & COLUMN(3)) - bits(other & COLUMN(3))) +
                bits(own & (COLUMN(2) | COLUMN(4))) - bits(other & (COLUMN(2) | COLUMN(4)));
    return score > 50 ? 50 : score < -50 ? -50 : score;
}

/* Score for the side to move, whose discs are `own`. A win is WIN plus the number of
 * sockets that stay free, so that a fast one is better. */
static int search(Bits own, Bits all, int count, int depth, int alpha, int beta) {
    if (count == CELLS) return 0;
    if (!(++nodes & 511) && clock) {
        clock->delay_ms(1);             /* the OS must run from time to time */
        if (limit && clock->ticks() - started > limit) stopped = 1;
    }
    if (stopped) return 0;

    Bits open = (all + FLOOR) & BOARD, other = own ^ all;
    if (winning(own, all) & open) return WIN + CELLS - count - 1;
    Bits threats = winning(other, all), forced = threats & open;
    if (forced) {
        if (forced & (forced - 1)) return -(WIN + CELLS - count - 2);
        open = forced;
    }
    if (depth <= 0) return judge(own, all);

    Bits id = own + all + FLOOR;
    Known *known = &table[((u32)id * 2654435761u ^ (u32)(id >> 32) * 40503u) >> 20];
    int first = -1, from = alpha;
    if (known->key == (u32)id && known->more == (u32)(id >> 32)) {
        first = known->move;
        if (known->depth >= depth) {
            if (known->bound == EXACT) return known->score;
            if (known->bound == LOWER && known->score > alpha) alpha = known->score;
            if (known->bound == UPPER && known->score < beta) beta = known->score;
            if (alpha >= beta) return known->score;
        }
    }
    int best = -127, move = 0;
    for (int i = -1; i < COLS; ++i) {
        int c = i < 0 ? first : ORDER[i];
        if (c < 0 || (i >= 0 && c == first)) continue;
        Bits disc = open & COLUMN(c);
        if (!disc) continue;
        int score = -search(other, all | disc, count + 1, depth - 1, -beta, -alpha);
        if (stopped) return 0;
        if (score > best) { best = score; move = c; }
        if (score > alpha) alpha = score;
        if (alpha >= beta) break;
    }
    known->key = (u32)id;
    known->more = (u32)(id >> 32);
    known->score = (s8)best;
    known->depth = (u8)depth;
    known->move = (u8)move;
    known->bound = best >= beta ? LOWER : best > from ? EXACT : UPPER;
    return best;
}

/* The best column at this depth. Moves within `slack` of the best are as good. */
static int best_move(Bits own, Bits all, int count, int depth, int slack, int first) {
    int score[COLS], best = -127, choices = 0, move = -1;
    Bits open = (all + FLOOR) & BOARD, forced = winning(own ^ all, all) & open;
    /* Even against two threats, block one: they may not have been seen. */
    if (forced && !(winning(own, all) & open)) open = forced;
    for (int i = -1; i < COLS; ++i) {
        int c = i < 0 ? first : ORDER[i];
        if (c < 0 || (i >= 0 && c == first)) continue;
        Bits disc = open & COLUMN(c);
        score[c] = -128;
        if (!disc) continue;
        if (winning(own, all) & disc) score[c] = WIN + CELLS - count - 1;
        else score[c] = -search(own ^ all, all | disc, count + 1, depth - 1, -127,
                                slack ? 127 : -best);
        if (stopped) return -1;
        if (score[c] > best) { best = score[c]; move = c; }
    }
    for (int c = 0; slack && c < COLS; ++c)
        if (score[c] > -128 && score[c] >= best - slack && random_below((u32)++choices) == 0) move = c;
    return move;
}

static int cpu_move(const Rack *b, int level) {
    Bits own = 0, all = 0;
    if (b->result) return -1;
    for (int c = 0; c < COLS; ++c)
        for (int r = 0; r < b->height[c]; ++r) {
            all |= BIT(c, r);
            if (b->disc[c][r] == CPU) own |= BIT(c, r);
        }
    nodes = 0;
    stopped = 0;
    limit = 0;
    started = clock ? clock->ticks() : 0;
    if (level == EASY) {
        Bits open = (all + FLOOR) & BOARD, good = winning(own, all) & open;
        if (!good && random_below(3)) good = winning(own ^ all, all) & open;
        if (!good) good = open;
        for (;;) {                      /* the middle is a little more likely */
            int c = (int)(random_below(4) + random_below(4));
            if (good & COLUMN(c)) return c;
        }
    }
    if (level == MEDIUM) return best_move(own, all, b->count, 4, 2, -1);
    int move = best_move(own, all, b->count, 4, 0, -1);
    limit = THINK_MS;
    for (int depth = 6; depth <= CELLS - b->count; ++depth) {
        int deeper = best_move(own, all, b->count, depth, 0, move);
        if (stopped) break;
        move = deeper;
    }
    return move;
}

#define PAPER     evo_rgb(255, 244, 216)
#define PLUM      evo_rgb(65, 27, 55)
#define JADE      evo_rgb(21, 128, 113)
#define SOCKET    evo_rgb(8, 41, 36)
#define MARIGOLD  evo_rgb(255, 211, 78)
#define ROSE      evo_rgb(255, 131, 159)

enum { RACK_Y = 41, RACK_H = 176, PITCH = 28, GRAVITY = 2600, NONE = -1000 };

static int column_x(int c) { return 26 + PITCH * c; }
static int row_y(int r) { return 199 - PITCH * r; }

/* Color of a disc at this distance from its middle, or 0 outside of it. */
static u16 disc_color(int who, int dx, int dy) {
    int d = dx * dx + dy * dy;
    if (d > 90) return 0;
    if (who == HUMAN) return d > 20 ? MARIGOLD : SOCKET;
    return dy >= -1 && dy <= 1 && dx >= -5 && dx <= 5 ? SOCKET : ROSE;
}

static void token(AppAPI *a, int x, int y, int who) {
    for (int dy = -11; dy <= 11; ++dy)
        for (int dx = -11; dx <= 11; ++dx) {
            if (dx * dx + dy * dy > 132) continue;
            u16 color = disc_color(who, dx, dy);
            fb_pixel(a, x + dx, y + dy, color ? color : SOCKET);
        }
}

/* A column of the rack. Its discs are `fall` pixels below their places, and one more
 * disc of `who` is at height y. All of them are behind the rack. */
static void draw_column(AppAPI *a, const Rack *b, int c, int fall, int who, int y) {
    int x = column_x(c);
    for (int r = 0; r < ROWS; ++r)
        for (int dy = -11; dy <= 11; ++dy) {
            int line = row_y(r) + dy, at = line - fall;
            /* The disc whose place this line is in, if the discs were not falling. */
            int place = (row_y(0) + PITCH / 2 - at) / PITCH;
            int resting = at <= row_y(0) + PITCH / 2 && place < b->height[c] ? b->disc[c][place] : EMPTY;
            for (int dx = -11; dx <= 11; ++dx) {
                if (dx * dx + dy * dy > 132) continue;
                u16 color = resting ? disc_color(resting, dx, at - row_y(place)) : 0;
                if (!color && who) color = disc_color(who, dx, line - y);
                fb_pixel(a, x + dx, line, color ? color : SOCKET);
            }
        }
}

static void show_rack(AppAPI *a) { evo_present_rows(a, RACK_Y, RACK_H); }

static int winning_disc(const Rack *b, int c, int r) {
    int who = b->disc[c][r];
    return who != EMPTY && who == b->result && streak(b, c, r) >= 4;
}

static void draw_line(AppAPI *a, const Rack *b, u16 color) {
    for (int c = 0; c < COLS; ++c)
        for (int r = 0; r < b->height[c]; ++r)
            if (winning_disc(b, c, r)) {
                a->fill_circle(column_x(c), row_y(r), 13, color);
                token(a, column_x(c), row_y(r), b->disc[c][r]);
            }
}

static void frame(AppAPI *a, const Rack *b, int cursor, int level, const char *status) {
    static const char NAMES[LEVELS][7] = { "EASY", "MEDIUM", "HARD" };
    a->clear(PAPER);
    a->fill_rect(0, 0, 320, 30, PLUM);
    a->draw_text(8, 3, "CONNECT 4", PAPER, 3);
    /* CE advances: 201px for the title; 89px for the subtitle. */
    a->fill_rect(215, 8, 2, 14, ROSE);
    a->draw_text(223, 11, "FOUR IN A ROW", MARIGOLD, 1);
    a->fill_round(8, RACK_Y, 204, RACK_H, JADE);
    for (int i = 0; !b->result && i < 6; ++i)
        a->fill_rect(column_x(cursor) - 5 + i, 32 + i, 11 - 2*i, 1, PLUM);
    for (int c = 0; c < COLS; ++c) draw_column(a, b, c, 0, EMPTY, 0);
    if (b->result) draw_line(a, b, C_WHITE);
    token(a, 238, 66, HUMAN);
    a->draw_text(257, 62, "YOU", PLUM, 1);
    token(a, 238, 95, CPU);
    a->draw_text(257, 91, "CPU", PLUM, 1);
    a->draw_text(224, 130, status, PLUM, 1);
    a->draw_text(224, 170, "LEVEL", JADE, 1);
    a->draw_text(224, 184, NAMES[level], PLUM, 1);
    for (int i = 0; !b->count && i < 4; ++i) {
        a->fill_rect(299 - i, 181 + i, 2*i + 1, 1, PLUM);
        a->fill_rect(299 - i, 193 - i, 2*i + 1, 1, PLUM);
    }
    a->draw_text_center(160, 226, b->result ? "ENTER new game     CLEAR exit" :
                        b->count ? "LEFT/RIGHT aim     ENTER drop     CLEAR exit" :
                        "UP/DOWN level     ENTER drop     CLEAR exit", PLUM, 1);
    a->present();
}

/* Distance after ms milliseconds of falling. */
static int fallen(u32 ms) { return (int)(ms * ms / 1000 * GRAVITY / 2000); }

/* Drop a disc with a small bounce, and put it on the rack. */
static void animate_drop(AppAPI *a, Rack *b, int c, int who) {
    int from = row_y(ROWS), depth = row_y(b->height[c]) - from;
    u32 start = a->ticks(), down = 0;
    while (fallen(down) < depth) ++down;
    u32 up = down / 5;                  /* the bounce starts with a fifth of the speed */
    for (;;) {
        u32 now = a->ticks() - start;
        if (now >= down + 2 * up) break;
        int y = from + fallen(now);
        if (now >= down) {
            u32 t = now - down;
            y = from + depth - (fallen(up) - fallen(t > up ? t - up : up - t));
        }
        draw_column(a, b, c, 0, who, y);
        show_rack(a);
        a->delay_ms(8);
    }
    drop(b, c, who);
    draw_column(a, b, c, 0, EMPTY, 0);
    show_rack(a);
}

static void animate_win(AppAPI *a, const Rack *b) {
    for (int i = 0; i < 6; ++i) {
        draw_line(a, b, i & 1 ? C_WHITE : JADE);
        show_rack(a);
        a->delay_ms(110);
    }
}

/* Open the bottom of the rack. */
static void animate_empty(AppAPI *a, Rack *b) {
    u32 start = a->ticks();
    a->fill_round(8, RACK_Y, 204, RACK_H, JADE);
    for (;;) {
        int fall = fallen(a->ticks() - start);
        if (fall > PITCH * ROWS) break;
        for (int c = 0; c < COLS; ++c) draw_column(a, b, c, fall, EMPTY, 0);
        show_rack(a);
        a->delay_ms(8);
    }
    reset(b);
}

static const char *status_text(const Rack *b, int cursor) {
    return b->result == HUMAN ? "You win!" : b->result == CPU ? "CPU wins" :
           b->result == DRAW ? "Draw game" : b->height[cursor] == ROWS ? "Column full" : "Your turn";
}

EVO_ENTRY {
    static Rack b;
    int cursor = COLS / 2, level = MEDIUM;
    clock = api;
    rng = api->ticks() * 2654435761u | 1;
    reset(&b);
    frame(api, &b, cursor, level, "Your turn");
    for (;;) {
        int k = api->wait_key();
        if (k == K_CLEAR) return 0;
        if (b.result) {
            if (k != K_ENTER) continue;
            animate_empty(api, &b);
            cursor = COLS / 2;
        } else if (k == K_LEFT && cursor > 0) --cursor;
        else if (k == K_RIGHT && cursor + 1 < COLS) ++cursor;
        else if (k == K_UP && !b.count && level + 1 < LEVELS) ++level;
        else if (k == K_DOWN && !b.count && level > 0) --level;
        else if (k == K_ENTER && b.height[cursor] < ROWS) {
            rng ^= api->ticks();
            if (!rng) rng = 1;
            animate_drop(api, &b, cursor, HUMAN);
            if (!b.result) {
                frame(api, &b, cursor, level, "Thinking...");
                u32 start = api->ticks();
                int c = cpu_move(&b, level);
                while (api->ticks() - start < 250) api->delay_ms(8);
                animate_drop(api, &b, c, CPU);
            }
            if (b.result == HUMAN || b.result == CPU) animate_win(api, &b);
        } else continue;
        frame(api, &b, cursor, level, status_text(&b, cursor));
    }
}
