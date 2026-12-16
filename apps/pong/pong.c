/* Pong */
#include "evo_api.h"
#include "evo_lib.h"

enum {
    W = 320, H = 240, TOP = 27,
    PW = 6, PH = 32, BALL = 5, LEFT = 12, RIGHT = W - LEFT - PW,
    MID = (TOP + H - PH) / 2, GOAL = 7,
    Q = 16, STEP_MS = 16, PLAYER_SPEED = 3, CPU_SPEED = 1,
    SERVE_X = 5 * Q / 4, SERVE_Y = Q / 2, HIT_GAIN = Q / 8,
    MAX_X = 5 * Q / 2, MAX_Y = 3 * Q / 2,
};
enum Phase { SERVE, RALLY, PAUSED, FINISHED };
typedef struct {
    int player, cpu;            /* paddle tops, pixels */
    int x, y, vx, vy;           /* ball top-left and step velocity, 1/Q pixels */
    int you, them;
    enum Phase phase;
} Match;

static int clamp(int x, int lo, int hi) {
    return x < lo ? lo : x > hi ? hi : x;
}

static void serve(Match *m, int direction) {
    m->player = m->cpu = MID;
    m->x = (W - BALL) * Q / 2;
    m->y = (TOP + H - BALL) * Q / 2;
    m->vx = direction * SERVE_X;
    m->vy = (m->you + m->them) % 2 ? -SERVE_Y : SERVE_Y;
    m->phase = (m->you == GOAL || m->them == GOAL) ? FINISHED : SERVE;
}

static void new_match(Match *m) {
    m->you = m->them = 0;
    serve(m, -1);
}

static void move_paddles(Match *m, int direction) {
    m->player = clamp(m->player + direction * PLAYER_SPEED, TOP, H - PH);
    /* CPU guards the middle until the approaching ball enters its half. */
    int target = MID;
    if (m->vx > 0 && m->x >= W * Q / 2)
        target = m->y / Q + (BALL - PH) / 2;
    int delta = clamp(target - m->cpu, -CPU_SPEED, CPU_SPEED);
    m->cpu = clamp(m->cpu + delta, TOP, H - PH);
}

static void step(Match *m, int direction) {
    if (m->phase != RALLY) return;
    move_paddles(m, direction);
    int old_x = m->x;
    m->x += m->vx;
    m->y += m->vy;
    /* Reflect the excess distance, retaining the fractional position. */
    int ceiling = TOP * Q, floor_y = (H - BALL) * Q;
    if (m->y < ceiling || m->y > floor_y) {
        int wall = m->y < ceiling ? ceiling : floor_y;
        m->y = 2 * wall - m->y;
        m->vy = -m->vy;
    }

    int leftward = m->vx < 0;
    int face = (leftward ? LEFT + PW : RIGHT - BALL) * Q;
    int crossed = leftward ? old_x >= face && m->x <= face
                           : old_x <= face && m->x >= face;
    int paddle = leftward ? m->player : m->cpu;
    if (crossed && m->y < (paddle + PH) * Q && m->y + BALL * Q > paddle * Q) {
        int speed = (leftward ? -m->vx : m->vx) + HIT_GAIN;
        m->vx = (leftward ? 1 : -1) * clamp(speed, 0, MAX_X);
        m->x = 2 * face - m->x;
        /* Tip shots are steeper; a centre hit sends the ball straight. */
        int offset = m->y - paddle * Q + (BALL - PH) * Q / 2;
        m->vy = clamp(offset / 8, -MAX_Y, MAX_Y);
    } else if (m->x < 0 || m->x > (W - BALL) * Q) {
        if (leftward) ++m->them;
        else ++m->you;
        serve(m, leftward ? -1 : 1);   /* next serve goes to the conceding side */
    }
}

#define COURT evo_rgb(48, 88, 72)     /* felt green */
#define BAR   evo_rgb(72, 40, 64)     /* plum */
#define NET   evo_rgb(96, 148, 120)   /* sage */
#define MINT  evo_rgb(120, 248, 224)
#define MELON evo_rgb(255, 176, 96)
#define LAMP  evo_rgb(255, 244, 188)  /* buttercream */

/* Draw court background and net slice (must match full-frame redraws). */
static void background(AppAPI *a, int x, int y, int w, int h) {
    fb_fill(a, x, y, w, h, COURT);
    int left = clamp(x, W / 2 - 1, W / 2 + 1);
    int right = clamp(x + w, W / 2 - 1, W / 2 + 1);
    if (left < right)
        for (int i = y; i < y + h; ++i)
            if ((i - TOP) % 12 < 5) fb_fill(a, left, i, right - left, 1, NET);
}

static void sprites(AppAPI *a, const Match *m) {
    fb_fill(a, LEFT, m->player, PW, PH, MINT);
    fb_fill(a, RIGHT, m->cpu, PW, PH, MELON);
    fb_fill(a, m->x / Q, m->y / Q, BALL, BALL, LAMP);
}

static void frame(AppAPI *a, const Match *m) {
    background(a, 0, TOP, W, H - TOP);
    fb_fill(a, 0, 0, W, TOP, BAR);
    a->draw_text(8, 5, "PONG", LAMP, 2);
    a->draw_text(95, 10, "YOU", MINT, 1);
    draw_int(a, 126, 5, m->you, MINT, 2);
    a->draw_text_center(160, 10, "TO 7", C_WHITE, 1);
    draw_int(a, 185, 5, m->them, MELON, 2);
    a->draw_text(209, 10, "CPU", MELON, 1);
    sprites(a, m);
    if (m->phase != RALLY) {
        const char *title = m->phase == PAUSED ? "PAUSED" :
                            m->phase == SERVE ? "READY TO SERVE" :
                            m->you == GOAL ? "YOU WIN" : "CPU WINS";
        const char *hint = m->phase == PAUSED ? "ENTER RESUMES" :
                           m->phase == SERVE ? "ENTER SERVES" : "ENTER REMATCH";
        fb_fill(a, 55, 96, 210, 74, BAR);
        a->draw_text_center(160, 105, title, LAMP, 2);
        a->draw_text_center(160, 133, hint, C_WHITE, 1);
        a->draw_text_center(160, 151, "UP/DOWN MOVE   CLEAR EXIT", MINT, 1);
    } else {
        a->draw_text(233, 10, "ENTER PAUSE", C_WHITE, 1);
    }
    a->present();
}

static void restore_move(AppAPI *a, int x, int y, int nx, int ny, int w, int h,
                         int *lo, int *hi) {
    if (x == nx && y == ny) return;
    int left = x < nx ? x : nx, right = (x > nx ? x : nx) + w;
    int top = y < ny ? y : ny, bottom = (y > ny ? y : ny) + h;
    background(a, left, top, right - left, bottom - top);
    if (top < *lo) *lo = top;
    if (bottom > *hi) *hi = bottom;
}

static void motion(AppAPI *a, const Match *old, const Match *m) {
    /* old is the last displayed state, not the penultimate physics step. */
    int lo = H, hi = TOP;
    restore_move(a, old->x / Q, old->y / Q, m->x / Q, m->y / Q, BALL, BALL, &lo, &hi);
    restore_move(a, LEFT, old->player, LEFT, m->player, PW, PH, &lo, &hi);
    restore_move(a, RIGHT, old->cpu, RIGHT, m->cpu, PW, PH, &lo, &hi);
    if (hi <= lo) return;
    /* Restore all backgrounds before drawing any overlapping sprite. */
    sprites(a, m);
    evo_present_rows(a, (u32)lo, (u32)(hi - lo));
}

EVO_ENTRY {
    Match m;
    new_match(&m);
    for (;;) {
        frame(api, &m);
        if (m.phase != RALLY) {
            int k = api->wait_key();
            if (k == K_CLEAR) return 0;
            if (k != K_ENTER) continue;
            if (m.phase == FINISHED) new_match(&m);
            m.phase = RALLY;
            continue;
        }

        u32 last = api->ticks(), held = 0;
        int direction = 0;
        int use_hold = api->api_version >= 5u && api->key_down;
        while (m.phase == RALLY) {
            int k = api->poll_key();
            if (k == K_CLEAR) return 0;
            if (k == K_ENTER) { m.phase = PAUSED; break; }
            if (k == K_UP || k == K_DOWN) {
                direction = k == K_UP ? -1 : 1;
                held = 7;       /* fallback bridge for older runtimes */
            }
            int hold_dir = 0;
            if (use_hold) {
                int up = api->key_down(K_UP) != 0;
                int down = api->key_down(K_DOWN) != 0;
                if (up != down) hold_dir = up ? -1 : 1;
            }
            u32 now = api->ticks(), elapsed = now - last;
            if (elapsed < STEP_MS) {
                api->delay_ms(STEP_MS - elapsed);
                continue;
            }
            /* Run at most three fixed steps before showing the result. */
            if (elapsed > 3 * STEP_MS) last = now - 3 * STEP_MS;
            Match before = m;
            while (now - last >= STEP_MS && m.phase == RALLY) {
                step(&m, use_hold ? hold_dir : (held ? direction : 0));
                if (!use_hold && held) --held;
                last += STEP_MS;
            }
            if (m.phase == RALLY) motion(api, &before, &m);
        }
    }
}
