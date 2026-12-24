/* DOOM NANO for Evo.
 *
 * Port of Doom Nano CE, Copyright (c) 2026 Alvajoy Asante, MIT License.
 * Doom Nano CE is based on doom-nano for Arduino by daveruiz.
 * The full license is in LICENSE in this directory.
 *
 * The map, font and artwork are not from either project. They are original to
 * rEVOluTIon, under the GNU GPL v3; make_data.py generates them.
 *
 * Changes from the CE version:
 *  - Draws RGB565 straight into api->fb. There is no 8bpp buffer or hardware
 *    palette, so fades and the damage flash rebuild a gray ramp and redraw.
 *  - Uses float throughout: the CE toolchain's `double` is also 32 bits wide.
 *  - Keeps time in milliseconds from api->ticks().
 *
 * Controls: arrows move and turn, 2ND fires, LEFT+RIGHT restarts, CLEAR quits.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "evo_api.h"
#include "evo_lib.h"

/* Apps built from one source file do not link the SDK libc. Unused functions
 * are dropped by --gc-sections. */
#include "libc/math.c"

#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))

/* Keeps the renderers' stack frames off the stack while presenting. */
#define NOINLINE __attribute__((noinline))

/* Display */
#define SCREEN_WIDTH   320
#define SCREEN_HEIGHT  240
#define HALF_WIDTH     (SCREEN_WIDTH / 2)
#define RENDER_HEIGHT  200              /* viewport; the HUD is below it */
#define VIEW_SCALE_X   (SCREEN_WIDTH / 128.0f)
#define VIEW_SCALE_Y   (RENDER_HEIGHT / 56.0f)
#define TEXT_SCALE     2
#define GUN_SCALE      3
#define LOGO_SCALE     3
#define SHADE_BLACK    0
#define SHADE_WHITE    255

/* Bitmaps; dimensions are in pixels unless noted */
#define FONT_ROW_BYTES 24
#define CHAR_MAP       " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.,-_(){}[]#"
#define CHAR_WIDTH     4
#define CHAR_HEIGHT    6
#define LOGO_WIDTH     72
#define LOGO_HEIGHT    47
#define GUN_WIDTH      32
#define GUN_HEIGHT     32
#define FIRE_WIDTH     24
#define FIRE_HEIGHT    20
#define IMP_SIZE       32
#define FIREBALL_SIZE  16
#define ITEM_SIZE      16
#define SPRITE_MAX_DIM 32

/* Level cells and entity types */
#define E_FLOOR    0x0
#define E_PLAYER   0x1
#define E_ENEMY    0x2
#define E_MEDIKIT  0x8
#define E_KEY      0x9
#define E_FIREBALL 0xA                  /* never in the map */
#define E_WALL     0xF

#define LEVEL_WIDTH  64
#define LEVEL_HEIGHT 57
#define LEVEL_SIZE   (LEVEL_WIDTH / 2 * LEVEL_HEIGHT)

#include "level_data.h"
#include "sprite_data.h"

/* Entity states */
enum { S_STAND, S_ALERT, S_FIRING, S_MELEE, S_HIT, S_DEAD, S_HIDDEN };

enum { INTRO, GAME_PLAY };

/* Game tuning, unchanged from the CE version */
#define FRAME_MS               66       /* about 15 fps */
#define FRAME_DELTA_MAX        2.0f
#define RES_DIVIDER            2
#define Z_RES_DIVIDER          2
#define DISTANCE_MULTIPLIER    20
#define MAX_RENDER_DEPTH       12
#define MAX_SPRITE_DEPTH       8
#define MAX_ENTITIES           10
#define MAX_STATIC_ENTITIES    28
#define GUN_TARGET_POS         18
#define GUN_SHOT_POS           (GUN_TARGET_POS + 4)
#define ROT_SPEED              .12f
#define ROT_ACCEL              .3f
#define MOV_SPEED              .2f
#define MOV_SPEED_INV          5
#define JOGGING_SPEED          .005f
#define ENEMY_SPEED            .02f
#define FIREBALL_SPEED         .2f
#define FIREBALL_ANGLES        45       /* angles per PI */
#define FADE_STEPS             16
#define FADE_STEP_MS           40
#define MAX_ENTITY_DISTANCE    200      /* distances are * DISTANCE_MULTIPLIER */
#define MAX_ENEMY_VIEW         80
#define ITEM_COLLIDER_DIST     6
#define ENEMY_COLLIDER_DIST    4
#define FIREBALL_COLLIDER_DIST 2
#define ENEMY_MELEE_DIST       6
#define ENEMY_MELEE_DAMAGE     8
#define ENEMY_FIREBALL_DAMAGE  20
#define GUN_MAX_DAMAGE         15
#define PI_F                   3.14159265f

/* 21.11 fixed point for the raycaster. Every intermediate fits 32 bits. */
typedef int32_t fixed;
#define FIX_SHIFT 11
#define FIX_ONE   (1 << FIX_SHIFT)
#define FIX_MAX   8388607
#define int2fx(n) ((fixed)(n) * FIX_ONE)
#define fx2int(f) ((int)((f) >> FIX_SHIFT))
#define flt2fx(f) ((fixed)((f) * FIX_ONE))

typedef uint16_t UID;                   /* type:4 x:6 y:6 */

typedef struct { float x, y; } Coords;

typedef struct {
    Coords pos, dir, plane;
    float velocity;
    uint8_t health;
    uint8_t keys;
} Player;

typedef struct {
    UID uid;
    Coords pos;
    uint8_t state;
    uint8_t health;                     /* movement angle for fireballs */
    uint8_t distance;
    uint8_t timer;
} Entity;

static AppAPI *api;

static uint8_t scene;
static bool exit_scene;
static bool quit_game;

static Player player;
static Entity entity[MAX_ENTITIES];
static UID static_entity[MAX_STATIC_ENTITIES];
static uint8_t num_entities;
static uint8_t num_static_entities;

static float delta;
static uint32_t start_ticks;
static uint32_t last_frame_ms;
static uint32_t frame_ms;               /* sampled once per frame */

static uint8_t zbuffer[SCREEN_WIDTH / Z_RES_DIVIDER];

static u16 ramp[256];                   /* shade -> RGB565 */
static uint8_t ramp_id;                 /* bumped on every ramp change */
static uint8_t flash_screen;
static bool invert_screen;

/* What the current gameplay frame looks like, so a fade can redraw it. */
static struct {
    float view_height;
    float jogging;
    uint8_t gun_pos;
    bool hud_visible;
} view;

static struct {
    bool valid, visible;
    uint8_t ramp_id, health, keys;
} drawn_hud;

/* The compiler may emit calls to these. Volatile stops it from turning the
 * loops back into calls to themselves. */
void *memset(void *dst, int value, size_t n)
{
    volatile uint8_t *d = dst;
    while (n--) *d++ = (uint8_t)value;
    return dst;
}

void *memcpy(void *restrict dst, const void *restrict src, size_t n)
{
    volatile uint8_t *d = dst;
    const uint8_t *s = src;
    while (n--) *d++ = *s++;
    return dst;
}

/* ---- Fixed point ------------------------------------------------------- */

static inline fixed fxmul(fixed a, fixed b)
{
    return (a * b) >> FIX_SHIFT;
}

/* Saturates on zero, which happens when a ray runs exactly along an axis. */
static inline fixed fxdiv(fixed a, fixed b)
{
    if (b == 0) return a < 0 ? -FIX_MAX : FIX_MAX;
    return a * FIX_ONE / b;
}

static inline fixed fxabs(fixed a)
{
    return a < 0 ? -a : a;
}

/* ---- Time and input ---------------------------------------------------- */

static uint32_t millis(void)
{
    return api->ticks() - start_ticks;
}

/* Walking animation phase. 1256637 ms is 1000 full turns; wrapping there keeps
 * float precision when the app has been open for hours. */
static float jogging_phase(void)
{
    return (float)(frame_ms % 1256637u) * JOGGING_SPEED;
}

static const uint8_t game_keys[] = { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_2ND, K_CLEAR };
static uint8_t keys_down;               /* one bit per entry of game_keys */

/* Sample the keys once per frame. */
static void scan_keys(void)
{
    bool v5 = api->api_version >= 5u;
    u16 event = api->poll_key();

    keys_down = 0;
    for (unsigned i = 0; i < sizeof game_keys; i++)
        if (v5 ? evo_key_down(api, game_keys[i]) != 0 : event == game_keys[i])
            keys_down |= (uint8_t)(1u << i);

    /* Held keys are read directly, but presses still queue up as events.
     * Discard them so that holding a key cannot fill the queue. */
    for (int i = 0; v5 && event && i < 8; i++) event = api->poll_key();
}

static bool key_held(uint8_t key)
{
    for (unsigned i = 0; i < sizeof game_keys; i++)
        if (game_keys[i] == key) return keys_down >> i & 1;
    return false;
}

/* Wait out the frame, then work out how much game time it covers. */
static void next_frame(void)
{
    uint32_t now = millis();
    uint32_t elapsed = now - last_frame_ms;

    if (elapsed < FRAME_MS) {
        api->delay_ms(FRAME_MS - elapsed);
        now = millis();
        elapsed = now - last_frame_ms;
    } else {
        api->delay_ms(1);               /* let the system run on slow frames too */
    }

    /* Capped so that a slow frame cannot step through a wall. */
    delta = (float)elapsed / FRAME_MS;
    if (delta > FRAME_DELTA_MAX) delta = FRAME_DELTA_MAX;

    last_frame_ms = now;
    frame_ms = now;
}

/* ---- Drawing ----------------------------------------------------------- */

/* Neutral gray: green gets the same 5-bit level as red and blue. */
static u16 gray565(unsigned v)
{
    unsigned g = v >> 3;
    return (u16)(g << 11 | (g << 1 | g >> 4) << 5 | g);
}

static void set_fade(unsigned level)
{
    for (unsigned i = 0; i < 256; i++) ramp[i] = gray565(i * level / 255);
    ramp_id++;
}

static void set_invert(bool invert)
{
    for (unsigned i = 0; i < 256; i++) ramp[i] = gray565(invert ? 255 - i : i);
    ramp_id++;
}

/* Fill [x0,x1) x [y0,y1), clipped to the screen width and to rows
 * [0,bottom). */
static void fill_span(int x0, int x1, int y0, int y1, int bottom, uint8_t shade)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_WIDTH) x1 = SCREEN_WIDTH;
    if (y1 > bottom) y1 = bottom;
    if (x1 <= x0) return;

    u16 color = ramp[shade];
    for (int y = y0; y < y1; y++) {
        volatile u16 *p = api->fb + y * SCREEN_WIDTH + x0;
        for (int n = x1 - x0; n; n--) *p++ = color;
    }
}

static inline bool bit_at(const uint8_t *row, int x)
{
    return row[x >> 3] & (0x80 >> (x & 7));
}

/* Draw the set bits of a 1bpp bitmap at an integer scale. */
static void draw_bitmap(int x, int y, const uint8_t *bitmap, int w, int h,
                        int scale, uint8_t shade, int bottom)
{
    for (int by = 0; by < h; by++, bitmap += (w + 7) / 8) {
        int sy = y + by * scale;
        for (int bx = 0; bx < w;) {
            if (!bit_at(bitmap, bx)) { bx++; continue; }
            int run = bx + 1;
            while (run < w && bit_at(bitmap, run)) run++;
            fill_span(x + bx * scale, x + run * scale, sy, sy + scale, bottom, shade);
            bx = run;
        }
    }
}

/* Draw a world sprite scaled by distance. Set mask bits are opaque. Occlusion
 * is tested once, at the sprite's left edge, as in the original. */
static void draw_sprite(int x, int y, const uint8_t *bitmap, const uint8_t *mask,
                        int size, int frame, float distance)
{
    int16_t xedge[SPRITE_MAX_DIM + 1];
    int row_bytes = size / 8;
    int tw = (int)(size * VIEW_SCALE_X / distance);
    int th = (int)(size * VIEW_SCALE_Y / distance);
    if (tw <= 0 || th <= 0) return;

    int zx = min(max(x, 0), SCREEN_WIDTH - 1) / Z_RES_DIVIDER;
    if (zbuffer[zx] < distance * DISTANCE_MULTIPLIER) return;
    if (x >= SCREEN_WIDTH || x + tw <= 0 || y >= RENDER_HEIGHT || y + th <= 0) return;

    for (int i = 0; i <= size; i++) xedge[i] = (int16_t)(x + i * tw / size);

    bitmap += row_bytes * size * frame;
    mask += row_bytes * size * frame;

    for (int sy = 0; sy < size; sy++, bitmap += row_bytes, mask += row_bytes) {
        int y0 = y + sy * th / size;
        int y1 = y + (sy + 1) * th / size;
        if (y1 <= 0 || y0 >= RENDER_HEIGHT || y1 <= y0) continue;

        for (int sx = 0; sx < size;) {
            if (!bit_at(mask, sx)) { sx++; continue; }
            bool white = bit_at(bitmap, sx);
            int run = sx + 1;
            while (run < size && bit_at(mask, run) && bit_at(bitmap, run) == white) run++;
            fill_span(xedge[sx], xedge[run], y0, y1, RENDER_HEIGHT,
                      white ? SHADE_WHITE : SHADE_BLACK);
            sx = run;
        }
    }
}

static void draw_char(int x, int y, char ch)
{
    static const char map[] = CHAR_MAP;
    int c = 0;
    while (map[c] && map[c] != ch) c++;
    if (!map[c]) return;

    /* Two 4-pixel characters share each byte. */
    for (int line = 0; line < CHAR_HEIGHT; line++) {
        const uint8_t *row = bmp_font + line * FONT_ROW_BYTES;
        int y0 = y + line * TEXT_SCALE;
        for (int n = 0; n < CHAR_WIDTH; n++) {
            if (!bit_at(row, c * CHAR_WIDTH + n)) continue;
            int x0 = x + n * TEXT_SCALE;
            fill_span(x0, x0 + TEXT_SCALE, y0, y0 + TEXT_SCALE, SCREEN_HEIGHT, SHADE_WHITE);
        }
    }
}

static void draw_text(int x, int y, const char *text, int space)
{
    for (; *text && x <= SCREEN_WIDTH; text++) {
        draw_char(x, y, *text);
        x += (CHAR_WIDTH + space) * TEXT_SCALE;
    }
}

static void draw_number(int x, int y, int value)
{
    char buf[12];
    draw_text(x, y, evo_itoa(value, buf), 1);
}

/* Paint one full column: black ceiling, shaded wall, black floor. */
static void draw_column(int x, int start_y, int end_y, uint8_t shade)
{
    start_y = min(max(start_y, 0), RENDER_HEIGHT);
    end_y = max(min(end_y, RENDER_HEIGHT), start_y);

    volatile u16 *p = api->fb + x;
    u16 black = ramp[SHADE_BLACK], wall = ramp[shade];
    int y = 0;
    for (; y < start_y; y++, p += SCREEN_WIDTH) { p[0] = black; p[1] = black; }
    for (; y < end_y; y++, p += SCREEN_WIDTH) { p[0] = wall; p[1] = wall; }
    for (; y < RENDER_HEIGHT; y++, p += SCREEN_WIDTH) { p[0] = black; p[1] = black; }
}
_Static_assert(RES_DIVIDER == 2, "draw_column writes two pixels per row");

/* ---- Level and entities ------------------------------------------------ */

/* Two cells per byte, with rows stored bottom up. */
static uint8_t get_block(uint8_t x, uint8_t y)
{
    if (x >= LEVEL_WIDTH || y >= LEVEL_HEIGHT) return E_FLOOR;
    uint8_t pair = level_data[((LEVEL_HEIGHT - 1 - y) * LEVEL_WIDTH + x) / 2];
    return x & 1 ? pair & 0x0F : pair >> 4;
}

static UID create_uid(uint8_t type, uint8_t x, uint8_t y)
{
    return (UID)(type << 12 | x << 6 | y);
}

static uint8_t uid_type(UID uid)
{
    return uid >> 12;
}

static uint8_t coords_distance(const Coords *a, const Coords *b)
{
    float dx = a->x - b->x, dy = a->y - b->y;
    float distance = sqrtf(dx * dx + dy * dy) * DISTANCE_MULTIPLIER;
    return distance > 255.0f ? 255 : (uint8_t)distance;
}

static void initialize_level(void)
{
    num_entities = 0;
    num_static_entities = 0;
    flash_screen = 0;
    invert_screen = false;

    for (int y = LEVEL_HEIGHT - 1; y >= 0; y--) {
        for (int x = 0; x < LEVEL_WIDTH; x++) {
            if (get_block((uint8_t)x, (uint8_t)y) != E_PLAYER) continue;
            player = (Player) {
                .pos = { x + 0.5f, y + 0.5f },
                .dir = { 1.0f, 0.0f },
                .plane = { 0.0f, -0.66f },
                .health = 100,
            };
            return;
        }
    }
}

static bool is_spawned(UID uid)
{
    for (int i = 0; i < num_entities; i++)
        if (entity[i].uid == uid) return true;
    return false;
}

static bool is_static(UID uid)
{
    for (int i = 0; i < num_static_entities; i++)
        if (static_entity[i] == uid) return true;
    return false;
}

static void add_entity(UID uid, float x, float y, uint8_t health)
{
    if (num_entities >= MAX_ENTITIES) return;
    entity[num_entities++] = (Entity) {
        .uid = uid, .pos = { x, y }, .state = S_STAND, .health = health,
    };
}

static void spawn_entity(uint8_t type, uint8_t x, uint8_t y)
{
    if (type == E_ENEMY || type == E_KEY || type == E_MEDIKIT)
        add_entity(create_uid(type, x, y), x + 0.5f, y + 0.5f, type == E_ENEMY ? 100 : 0);
}

static void spawn_fireball(float x, float y)
{
    UID uid = create_uid(E_FIREBALL, (uint8_t)x, (uint8_t)y);
    if (num_entities >= MAX_ENTITIES || is_spawned(uid)) return;

    int dir = FIREBALL_ANGLES +
              (int)(atan2f(y - player.pos.y, x - player.pos.x) / PI_F * FIREBALL_ANGLES);
    if (dir < 0) dir += FIREBALL_ANGLES * 2;
    add_entity(uid, x, y, (uint8_t)dir);
}

static void remove_entity(UID uid, bool make_static)
{
    int i = 0;
    while (i < num_entities && entity[i].uid != uid) i++;
    if (i == num_entities) return;

    if (make_static && num_static_entities < MAX_STATIC_ENTITIES && !is_static(uid))
        static_entity[num_static_entities++] = uid;

    num_entities--;
    for (; i < num_entities; i++) entity[i] = entity[i + 1];
}

/* Returns what blocks the move, or 0. */
static UID detect_collision(const Coords *pos, float dx, float dy, bool only_walls)
{
    uint8_t x = (uint8_t)(pos->x + dx);
    uint8_t y = (uint8_t)(pos->y + dy);
    if (get_block(x, y) == E_WALL) return create_uid(E_WALL, x, y);
    if (only_walls) return 0;

    for (int i = 0; i < num_entities; i++) {
        Entity *e = &entity[i];
        if (&e->pos == pos || uid_type(e->uid) != E_ENEMY ||
            e->state == S_DEAD || e->state == S_HIDDEN) continue;

        /* Only block while getting closer. */
        uint8_t distance = coords_distance(pos, &e->pos);
        if (distance < ENEMY_COLLIDER_DIST && distance < e->distance) return e->uid;
    }
    return 0;
}

/* Move along each axis independently. Returns true if anything was hit. */
static bool update_position(Coords *pos, float dx, float dy, bool only_walls)
{
    UID hit_x = detect_collision(pos, dx, 0, only_walls);
    UID hit_y = detect_collision(pos, 0, dy, only_walls);
    if (!hit_x) pos->x += dx;
    if (!hit_y) pos->y += dy;
    return hit_x || hit_y;
}

/* World position to camera space: y is depth, x the lateral offset. */
static Coords translate_into_view(const Coords *pos)
{
    float x = pos->x - player.pos.x;
    float y = pos->y - player.pos.y;
    float inv_det = 1.0f / (player.plane.x * player.dir.y - player.dir.x * player.plane.y);
    return (Coords) {
        inv_det * (player.dir.y * x - player.dir.x * y),
        inv_det * (-player.plane.y * x + player.plane.x * y),
    };
}

static void fire(void)
{
    for (int i = 0; i < num_entities; i++) {
        Entity *e = &entity[i];
        if (uid_type(e->uid) != E_ENEMY || e->state == S_DEAD || e->state == S_HIDDEN) continue;

        Coords t = translate_into_view(&e->pos);
        if (fabsf(t.x) >= 20 || t.y <= 0) continue;

        /* A zero divisor gives infinity, which the comparison clamps. */
        float power = GUN_MAX_DAMAGE / (fabsf(t.x) * e->distance) / 5;
        uint8_t damage = power > GUN_MAX_DAMAGE ? GUN_MAX_DAMAGE : (uint8_t)power;
        if (damage > 0) {
            e->health = (uint8_t)max(0, e->health - damage);
            e->state = S_HIT;
            e->timer = 4;
        }
    }
}

static void hurt_player(int damage)
{
    player.health = (uint8_t)max(0, player.health - damage);
    flash_screen = 1;
}

static void update_enemy(Entity *e)
{
    if (e->health == 0) {
        if (e->state != S_DEAD) {
            e->state = S_DEAD;
            e->timer = 6;
        }
    } else if (e->state == S_HIT || e->state == S_FIRING) {
        if (e->timer == 0) {
            e->state = S_ALERT;
            e->timer = 40;              /* delay before the next fireball */
        }
    } else if (e->distance > ENEMY_MELEE_DIST && e->distance < MAX_ENEMY_VIEW) {
        if (e->state != S_ALERT) {
            e->state = S_ALERT;
            e->timer = 20;
        } else if (e->timer == 0) {
            spawn_fireball(e->pos.x, e->pos.y);
            e->state = S_FIRING;
            e->timer = 6;
        } else {
            update_position(&e->pos,
                            (player.pos.x - e->pos.x) * ENEMY_SPEED * delta,
                            (player.pos.y - e->pos.y) * ENEMY_SPEED * delta, true);
        }
    } else if (e->distance <= ENEMY_MELEE_DIST) {
        if (e->state != S_MELEE) {
            e->state = S_MELEE;
            e->timer = 10;
        } else if (e->timer == 0) {
            hurt_player(ENEMY_MELEE_DAMAGE);
            e->timer = 14;
        }
    } else {
        e->state = S_STAND;
    }
}

static void update_entities(void)
{
    int i = 0;
    while (i < num_entities) {
        Entity *e = &entity[i];
        e->distance = coords_distance(&player.pos, &e->pos);
        if (e->timer > 0) e->timer--;

        if (e->distance > MAX_ENTITY_DISTANCE) {
            remove_entity(e->uid, true);
            continue;                   /* the next entity is now at i */
        }
        if (e->state == S_HIDDEN) {
            i++;
            continue;
        }

        switch (uid_type(e->uid)) {
        case E_ENEMY:
            update_enemy(e);
            break;

        case E_FIREBALL: {
            bool gone = e->distance < FIREBALL_COLLIDER_DIST;
            if (gone) {
                hurt_player(ENEMY_FIREBALL_DAMAGE);
            } else {
                float angle = (float)e->health / FIREBALL_ANGLES * PI_F;
                gone = update_position(&e->pos, cosf(angle) * FIREBALL_SPEED,
                                       sinf(angle) * FIREBALL_SPEED, true);
            }
            if (gone) {
                remove_entity(e->uid, false);
                continue;
            }
            break;
        }

        case E_MEDIKIT:
            if (e->distance < ITEM_COLLIDER_DIST) {
                e->state = S_HIDDEN;
                player.health = (uint8_t)min(100, player.health + 50);
                flash_screen = 1;
            }
            break;

        case E_KEY:
            if (e->distance < ITEM_COLLIDER_DIST) {
                e->state = S_HIDDEN;
                player.keys++;
                flash_screen = 1;
            }
            break;
        }
        i++;
    }
}

/* ---- Rendering --------------------------------------------------------- */

/* Raycast the level. Also spawns entities as their cells come into view. */
static NOINLINE void render_map(float view_height)
{
    /* Limits 1/ray for rays close to an axis, so the DDA sums stay small. */
    const fixed delta_max = int2fx(64);

    UID last_uid = 0;
    fixed pos_x = flt2fx(player.pos.x), pos_y = flt2fx(player.pos.y);
    fixed dir_x = flt2fx(player.dir.x), dir_y = flt2fx(player.dir.y);
    fixed plane_x = flt2fx(player.plane.x), plane_y = flt2fx(player.plane.y);
    fixed bob = flt2fx(view_height * VIEW_SCALE_Y);

    for (int x = 0; x < SCREEN_WIDTH; x += RES_DIVIDER) {
        fixed camera_x = int2fx(2 * x) / SCREEN_WIDTH - FIX_ONE;
        fixed ray_x = dir_x + fxmul(plane_x, camera_x);
        fixed ray_y = dir_y + fxmul(plane_y, camera_x);

        uint8_t map_x = (uint8_t)fx2int(pos_x);
        uint8_t map_y = (uint8_t)fx2int(pos_y);

        fixed delta_x = min(fxabs(fxdiv(FIX_ONE, ray_x)), delta_max);
        fixed delta_y = min(fxabs(fxdiv(FIX_ONE, ray_y)), delta_max);

        int step_x = ray_x < 0 ? -1 : 1;
        int step_y = ray_y < 0 ? -1 : 1;
        fixed side_x = fxmul(ray_x < 0 ? pos_x - int2fx(map_x)
                                       : int2fx(map_x) + FIX_ONE - pos_x, delta_x);
        fixed side_y = fxmul(ray_y < 0 ? pos_y - int2fx(map_y)
                                       : int2fx(map_y) + FIX_ONE - pos_y, delta_y);

        bool hit = false, side = false;
        for (int depth = 0; !hit && depth < MAX_RENDER_DEPTH; depth++) {
            side = side_x >= side_y;
            if (side) {
                side_y += delta_y;
                map_y = (uint8_t)(map_y + step_y);
            } else {
                side_x += delta_x;
                map_x = (uint8_t)(map_x + step_x);
            }

            uint8_t block = get_block(map_x, map_y);
            if (block == E_WALL) {
                hit = true;
            } else if (block == E_ENEMY || (block & 0x08)) {
                UID uid = create_uid(block, map_x, map_y);
                if (last_uid != uid && !is_spawned(uid)) {
                    spawn_entity(block, map_x, map_y);
                    last_uid = uid;
                }
            }
        }

        if (!hit) {
            draw_column(x, 0, 0, SHADE_BLACK);
            zbuffer[x / Z_RES_DIVIDER] = 255;
            continue;
        }

        fixed distance = side
            ? fxdiv(int2fx(map_y) - pos_y + int2fx((1 - step_y) / 2), ray_y)
            : fxdiv(int2fx(map_x) - pos_x + int2fx((1 - step_x) / 2), ray_x);
        distance = min(max(distance, FIX_ONE), int2fx(MAX_RENDER_DEPTH));

        zbuffer[x / Z_RES_DIVIDER] = (uint8_t)min(fx2int(distance * DISTANCE_MULTIPLIER), 255);

        /* Walls fade with distance; those facing along y are darker so that
         * corners stay readable. */
        int shade = 255 - distance * 255 / int2fx(MAX_RENDER_DEPTH);
        if (side) shade -= 48;
        shade = max(shade, 24);

        int half = fx2int(fxdiv(int2fx(RENDER_HEIGHT), distance)) / 2;
        int middle = fx2int(fxdiv(bob, distance)) + RENDER_HEIGHT / 2;
        draw_column(x, middle - half, middle + half, (uint8_t)shade);
    }
}

/* Comb sort, far to near, so that nearer sprites are drawn last. */
static void sort_entities(void)
{
    int gap = num_entities;
    bool swapped = false;

    while (gap > 1 || swapped) {
        gap = gap * 10 / 13;
        if (gap == 9 || gap == 10) gap = 11;
        if (gap < 1) gap = 1;
        swapped = false;

        for (int i = 0; i + gap < num_entities; i++) {
            if (entity[i].distance < entity[i + gap].distance) {
                Entity tmp = entity[i];
                entity[i] = entity[i + gap];
                entity[i + gap] = tmp;
                swapped = true;
            }
        }
    }
}

static int imp_frame(const Entity *e)
{
    switch (e->state) {
    case S_ALERT:  return (int)(frame_ms / 500 % 2);    /* walking */
    case S_FIRING: return 2;
    case S_HIT:    return 3;
    case S_MELEE:  return e->timer > 10 ? 2 : 1;
    case S_DEAD:   return e->timer > 0 ? 3 : 4;
    default:       return 0;
    }
}

static NOINLINE void render_entities(float view_height)
{
    sort_entities();

    for (int i = 0; i < num_entities; i++) {
        const Entity *e = &entity[i];
        if (e->state == S_HIDDEN) continue;

        Coords t = translate_into_view(&e->pos);
        if (t.y <= 0.1f || t.y > MAX_SPRITE_DEPTH) continue;

        int x = (int)(HALF_WIDTH * (1.0f + t.x / t.y));
        int y = (int)(RENDER_HEIGHT / 2 + view_height * VIEW_SCALE_Y / t.y);
        if (x < -HALF_WIDTH || x > SCREEN_WIDTH + HALF_WIDTH) continue;

        uint8_t type = uid_type(e->uid);
        switch (type) {
        case E_ENEMY:
            draw_sprite(x - (int)(IMP_SIZE / 2 * VIEW_SCALE_X / t.y),
                        y - (int)(8 * VIEW_SCALE_Y / t.y),
                        bmp_imp_bits, bmp_imp_mask, IMP_SIZE, imp_frame(e), t.y);
            break;
        case E_FIREBALL:
            draw_sprite(x - (int)(FIREBALL_SIZE / 2 * VIEW_SCALE_X / t.y),
                        y - (int)(FIREBALL_SIZE / 2 * VIEW_SCALE_Y / t.y),
                        bmp_fireball_bits, bmp_fireball_mask, FIREBALL_SIZE, 0, t.y);
            break;
        case E_MEDIKIT:
        case E_KEY:
            draw_sprite(x - (int)(ITEM_SIZE / 2 * VIEW_SCALE_X / t.y),
                        y + (int)(5 * VIEW_SCALE_Y / t.y),
                        bmp_items_bits, bmp_items_mask, ITEM_SIZE, type == E_KEY, t.y);
            break;
        }
    }
}

static NOINLINE void render_gun(int gun_pos, float jogging)
{
    float phase = jogging_phase();
    int x = (SCREEN_WIDTH - GUN_WIDTH * GUN_SCALE) / 2
            + (int)(sinf(phase) * 10 * jogging * GUN_SCALE);
    int y = RENDER_HEIGHT - gun_pos * GUN_SCALE
            + (int)(fabsf(cosf(phase)) * 8 * jogging * GUN_SCALE);

    if (gun_pos > GUN_SHOT_POS - 2)
        draw_bitmap(x + 6 * GUN_SCALE, y - 11 * GUN_SCALE, bmp_fire_bits,
                    FIRE_WIDTH, FIRE_HEIGHT, GUN_SCALE, SHADE_WHITE, RENDER_HEIGHT);
    draw_bitmap(x, y, bmp_gun_mask, GUN_WIDTH, GUN_HEIGHT, GUN_SCALE, SHADE_BLACK, RENDER_HEIGHT);
    draw_bitmap(x, y, bmp_gun_bits, GUN_WIDTH, GUN_HEIGHT, GUN_SCALE, SHADE_WHITE, RENDER_HEIGHT);
}

/* Redraw the HUD strip if anything in it changed. */
static void render_hud(void)
{
    if (drawn_hud.valid && drawn_hud.visible == view.hud_visible &&
        drawn_hud.ramp_id == ramp_id && drawn_hud.health == player.health &&
        drawn_hud.keys == player.keys) return;

    drawn_hud.valid = true;
    drawn_hud.visible = view.hud_visible;
    drawn_hud.ramp_id = ramp_id;
    drawn_hud.health = player.health;
    drawn_hud.keys = player.keys;

    fill_span(0, SCREEN_WIDTH, RENDER_HEIGHT, SCREEN_HEIGHT, SCREEN_HEIGHT, SHADE_BLACK);
    if (view.hud_visible) {
        int y = RENDER_HEIGHT + 8;
        draw_text(4, y, "{}", 0);                       /* health symbol */
        draw_number(4 + 12 * TEXT_SCALE, y, player.health);
        draw_text(4 + 40 * TEXT_SCALE, y, "[]", 0);     /* keys symbol */
        draw_number(4 + 52 * TEXT_SCALE, y, player.keys);
    }
}

static void draw_game(void)
{
    render_map(view.view_height);
    render_entities(view.view_height);
    render_gun(view.gun_pos, view.jogging);
    render_hud();
    /* Always the whole frame. Calculators reset about a second into the game,
     * which is when it used to start calling present_rows(). */
    api->present();
}

static void draw_intro(bool prompt)
{
    fill_span(0, SCREEN_WIDTH, 0, SCREEN_HEIGHT, SCREEN_HEIGHT, SHADE_BLACK);
    draw_bitmap((SCREEN_WIDTH - LOGO_WIDTH * LOGO_SCALE) / 2,
                (SCREEN_HEIGHT - LOGO_HEIGHT * LOGO_SCALE) / 3, bmp_logo_bits,
                LOGO_WIDTH, LOGO_HEIGHT, LOGO_SCALE, SHADE_WHITE, SCREEN_HEIGHT);
    if (prompt) draw_text(SCREEN_WIDTH / 2 - 25 * TEXT_SCALE, SCREEN_HEIGHT * 8 / 10, "PRESS FIRE", 1);
    api->present();
}

/* ---- Scenes ------------------------------------------------------------ */

static void jump_to(uint8_t target)
{
    scene = target;
    exit_scene = true;
}

static void quit(void)
{
    quit_game = true;
    exit_scene = true;
}

static void loop_intro(void)
{
    set_fade(255);
    draw_intro(false);
    api->delay_ms(1000);
    draw_intro(true);

    while (!exit_scene) {
        scan_keys();
        if (key_held(K_CLEAR)) quit();
        else if (key_held(K_2ND)) jump_to(GAME_PLAY);
        else api->delay_ms(10);
    }
}

static void rotate(Coords *v, float s, float c)
{
    float x = v->x;
    v->x = x * c - v->y * s;
    v->y = x * s + v->y * c;
}

static void loop_game_play(void)
{
    bool gun_fired = false;
    float rot_velocity = 0;
    int fade = 0;

    initialize_level();
    view.view_height = 0;
    view.jogging = 0;
    view.gun_pos = 0;
    view.hud_visible = false;
    drawn_hud.valid = false;

    do {
        next_frame();
        scan_keys();
        if (key_held(K_CLEAR)) {
            quit();
            break;
        }
        if (key_held(K_LEFT) && key_held(K_RIGHT)) {
            jump_to(INTRO);
            break;
        }
        bool firing = key_held(K_2ND);

        if (player.health > 0) {
            if (key_held(K_UP)) player.velocity += (MOV_SPEED - player.velocity) * .4f;
            else if (key_held(K_DOWN)) player.velocity += (-MOV_SPEED - player.velocity) * .4f;
            else player.velocity *= .5f;
            view.jogging = fabsf(player.velocity) * MOV_SPEED_INV;

            /* The turn rate ramps up so that a tap makes a small adjustment,
             * and stops dead on release to avoid overshooting. */
            if (key_held(K_RIGHT)) rot_velocity += (-ROT_SPEED - rot_velocity) * ROT_ACCEL;
            else if (key_held(K_LEFT)) rot_velocity += (ROT_SPEED - rot_velocity) * ROT_ACCEL;
            else rot_velocity = 0;

            if (fabsf(rot_velocity) < 0.0005f) {
                rot_velocity = 0;
            } else {
                float s = sinf(rot_velocity * delta), c = cosf(rot_velocity * delta);
                rotate(&player.dir, s, c);
                rotate(&player.plane, s, c);
            }

            view.view_height = fabsf(sinf(jogging_phase())) * 6 * view.jogging;

            if (view.gun_pos > GUN_TARGET_POS) {
                view.gun_pos--;                         /* recoil */
            } else if (view.gun_pos < GUN_TARGET_POS) {
                view.gun_pos += 2;                      /* being raised */
            } else if (!gun_fired && firing) {
                view.gun_pos = GUN_SHOT_POS;
                gun_fired = true;
                fire();
            } else if (gun_fired && !firing) {
                gun_fired = false;
            }
        } else {
            if (view.view_height > -10) view.view_height--;
            else if (firing) jump_to(INTRO);

            if (view.gun_pos > 1) view.gun_pos -= 2;
        }

        if (fabsf(player.velocity) > 0.003f) {
            update_position(&player.pos, player.dir.x * player.velocity * delta,
                            player.dir.y * player.velocity * delta, false);
        } else {
            player.velocity = 0;
        }

        update_entities();

        /* The ramp has to be final before anything is drawn with it. */
        if (fade < FADE_STEPS) {
            set_fade(255 * (unsigned)fade / (FADE_STEPS - 1));
            fade++;
        } else {
            view.hud_visible = true;
        }
        if (flash_screen > 0) {
            invert_screen = !invert_screen;
            flash_screen--;
            set_invert(invert_screen);
        } else if (invert_screen) {
            invert_screen = false;
            set_invert(false);
        }

        draw_game();
    } while (!exit_scene);
}

/* Run one scene, then fade it out by redrawing its last frame darker. */
static void run_scene(void)
{
    uint8_t current = scene;

    exit_scene = false;
    if (current == INTRO) loop_intro();
    else loop_game_play();

    for (unsigned i = 0; i < FADE_STEPS; i++) {
        set_fade(255 - 255 * i / (FADE_STEPS - 1));
        if (current == INTRO) draw_intro(true);
        else draw_game();
        scan_keys();                    /* keeps the event queue empty */
        api->delay_ms(FADE_STEP_MS);
    }
}

static void run_game(AppAPI *table)
{
    api = table;
    start_ticks = api->ticks();
    last_frame_ms = 0;
    scene = INTRO;
    quit_game = false;

    while (!quit_game) run_scene();

    /* Do not leave the CLEAR press for the launcher to act on. */
    for (int i = 0; i < 100 && evo_key_down(api, K_CLEAR); i++) api->delay_ms(10);
    for (int i = 0; i < 16 && api->poll_key(); i++) { }
}

EVO_ENTRY {
    run_game(api);
    return 0;
}
