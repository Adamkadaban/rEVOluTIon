/* Connect 4 */
#include "evo_api.h"
#include "evo_lib.h"

enum { COLS = 7, ROWS = 6 };
enum { EMPTY, HUMAN, CPU, DRAW };
typedef struct {
    u8 disc[COLS][ROWS]; /* row zero is the floor */
    u8 height[COLS], count, result;
} Rack;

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
    else if (b->count == COLS * ROWS) b->result = DRAW;
    return r;
}

/* 2-ply lookahead: own line strength minus best reply; ties favor center. */
static int cpu_move(Rack *b) {
    static const u8 order[COLS] = {3,2,4,1,5,0,6};
    int best = -1000, move = -1;
    if (b->result) return -1;
    for (int i = 0; i < COLS; ++i) {
        int c = order[i], r = b->height[c];
        if (r == ROWS) continue;
        b->disc[c][r] = CPU;
        ++b->height[c];
        int own = streak(b, c, r), threat = 0;
        for (int x = 0; own < 4 && x < COLS; ++x) {
            int y = b->height[x];
            if (y == ROWS) continue;
            b->disc[x][y] = HUMAN;
            int n = streak(b, x, y);
            b->disc[x][y] = EMPTY;
            if (n > threat) threat = n;
        }
        --b->height[c];
        b->disc[c][r] = EMPTY;
        if (own >= 4) return c;
        int score = own * own - (threat >= 4 ? 100 : threat * threat);
        if (score > best) { best = score; move = c; }
    }
    return move;
}

#define PAPER     evo_rgb(255, 244, 216)
#define PLUM      evo_rgb(65, 27, 55)
#define JADE      evo_rgb(21, 128, 113)
#define SOCKET    evo_rgb(8, 41, 36)
#define MARIGOLD  evo_rgb(255, 211, 78)
#define ROSE      evo_rgb(255, 131, 159)

static void token(AppAPI *a, int x, int y, int who) {
    a->fill_circle(x, y, 11, SOCKET);
    if (who == EMPTY) return;
    a->fill_circle(x, y, 9, who == HUMAN ? MARIGOLD : ROSE);
    if (who == HUMAN) a->fill_circle(x, y, 4, SOCKET);
    else a->fill_rect(x - 5, y - 1, 11, 3, SOCKET);
}

static int winning_disc(const Rack *b, int c, int r) {
    int who = b->disc[c][r];
    return who != EMPTY && who == b->result && streak(b, c, r) >= 4;
}

static void frame(AppAPI *a, const Rack *b, int cursor) {
    int full = b->height[cursor] == ROWS;
    a->clear(PAPER);
    a->fill_rect(0, 0, 320, 30, PLUM);
    a->draw_text(8, 3, "CONNECT 4", PAPER, 3);
    /* CE advances: 201px for the title; 89px for the subtitle. */
    a->fill_rect(215, 8, 2, 14, ROSE);
    a->draw_text(223, 11, "FOUR IN A ROW", MARIGOLD, 1);
    a->fill_round(8, 41, 204, 176, JADE);
    for (int c = 0; c < COLS; ++c) {
        int x = 26 + 28 * c;
        if (!b->result && c == cursor) {
            for (int i = 0; i < 6; ++i)
                a->fill_rect(x - 5 + i, 32 + i, 11 - 2*i, 1, PLUM);
        }
        for (int r = 0; r < ROWS; ++r) {
            int y = 199 - 28*r, who = b->disc[c][r];
            if (winning_disc(b, c, r)) a->fill_circle(x, y, 13, C_WHITE);
            token(a, x, y, who);
        }
    }
    token(a, 238, 66, HUMAN);
    a->draw_text(257, 62, "YOU", PLUM, 1);
    token(a, 238, 95, CPU);
    a->draw_text(257, 91, "CPU", PLUM, 1);
    a->draw_text(224, 144, b->result == HUMAN ? "You win!" :
        b->result == CPU ? "CPU wins" : b->result == DRAW ? "Draw game" :
        full ? "Column full" : "Your turn", PLUM, 1);
    a->draw_text_center(160, 226, b->result ? "ENTER new game     CLEAR exit" :
                        "LEFT/RIGHT aim     ENTER drop     CLEAR exit", PLUM, 1);
    a->present();
}

EVO_ENTRY {
    Rack b;
    int cursor = COLS / 2;
    reset(&b);
    frame(api, &b, cursor);
    for (;;) {
        int k = api->wait_key();
        if (k == K_CLEAR) return 0;
        if (b.result) {
            if (k != K_ENTER) continue;
            reset(&b);
            cursor = COLS / 2;
        } else if (k == K_LEFT && cursor > 0) --cursor;
        else if (k == K_RIGHT && cursor + 1 < COLS) ++cursor;
        else if (k == K_ENTER && drop(&b, cursor, HUMAN) >= 0) {
            if (!b.result) drop(&b, cpu_move(&b), CPU);
        } else continue;
        frame(api, &b, cursor);
    }
}
