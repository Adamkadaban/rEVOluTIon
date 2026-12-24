/* Plays scripted input through one build of the game and prints a line of
 * state plus a pixel hash per frame. Built twice by check.py: with -DREFERENCE
 * around Doom Nano CE, and without around the Evo port.
 *
 * usage: trace SEED FRAMES [DUMP_FRAME DUMP_FILE]
 */
#ifdef REFERENCE
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define double float                    /* the CE toolchain's double is 32-bit */
#define main reference_main
#define sqrt sqrtf
#define sin sinf
#define cos cosf
#define atan2 atan2f
#define fabs fabsf
#undef CLOCKS_PER_SEC
#define CLOCKS_PER_SEC 1000             /* the Evo clock is in milliseconds */
#define clock mock_clock
clock_t mock_clock(void);
#include "types.c"
#include "entities.c"
/* Only the logic is compared: both builds use the port's map and artwork. The
 * reference declares its data extern, so drop the port's `static`. */
#define level_data reference_level_data
#include "level.c"
#undef level_data
#include "sprites.h"
#define static
extern const uint8_t level_data[];
#include "level_data.h"
#include "sprite_data.h"
#undef static
#include "input.c"
#include "display.c"
#include "main.c"
#undef main
#undef double
#else
#include "doomnano.c"
#endif

#include <stdio.h>
#include <stdlib.h>

static unsigned seed, frame, frames;
static unsigned now_ms = 1000;          /* the reference spins until this passes 66 */
static long dump_frame = -1;
static const char *dump_file;

static unsigned mix(unsigned v)
{
    v = (v + seed * 7919u) * 2654435761u;
    v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
    return v;
}

/* Seeds rotate through three players: one wanders, one also hunts imps, and
 * one walks up to imps without shooting. Seed 0 only holds UP. After dying they press nothing. */
static int script_key(int key)
{
    unsigned r = mix(frame / 12), q = mix(frame / 7 + 100000);
    int keys_down[64] = {
        [4] = r % 8 < 6, [1] = r % 8 == 6, [2] = q % 5 == 1, [3] = q % 5 == 2 || q % 5 == 3,
        [54] = frame % 9 < 3, [15] = frame >= frames,
    };

    if (seed == 0) return key == (frame < frames ? 4 : 15);     /* walk forward from the spawn */

    if (seed % 3 && !(frame / 200 % 4 == 3)) {
        float best = 1e9f, turn = 0;
        for (int i = 0; i < num_entities; i++) {
            if (entity[i].uid >> 12 != E_ENEMY || entity[i].health == 0) continue;
            float x = entity[i].pos.x - player.pos.x, y = entity[i].pos.y - player.pos.y;
            float d = x * x + y * y;
            if (d >= best) continue;
            best = d;
            turn = player.dir.x * y - player.dir.y * x;
        }
        if (best < 1e9f) {
            keys_down[2] = turn > .05f;
            keys_down[3] = turn < -.05f;
            keys_down[1] = 0;
            keys_down[4] = best > (seed % 3 == 1 ? 4.f : .05f);
        }
    }
    if (seed % 3 == 2) keys_down[54] = 0;
    if (!player.health) keys_down[54] = 0;
    return keys_down[key];
}

static void end_frame(const uint16_t *pixels)
{
    unsigned hash = 2166136261u;
    for (int i = 0; i < 320 * 240; i++) hash = (hash ^ pixels[i]) * 16777619u;

    unsigned state = 2166136261u;
    int dead = 0;
    for (int i = 0; i < num_entities; i++) {
        unsigned v[] = { entity[i].uid, (unsigned)(int)(entity[i].pos.x * 4096),
                         (unsigned)(int)(entity[i].pos.y * 4096), entity[i].state,
                         entity[i].health, entity[i].distance, entity[i].timer };
        for (unsigned j = 0; j < sizeof v / sizeof *v; j++) state = (state ^ v[j]) * 16777619u;
        dead += entity[i].state == S_DEAD;
    }
    printf("%u %.6f %.6f %.6f %u %u n=%u st=%u dead=%d %08x %08x\n", frame,
           (float)player.pos.x, (float)player.pos.y, (float)player.dir.x,
           player.health, player.keys, num_entities, num_static_entities, dead, state, hash);

    if ((long)frame == dump_frame) {
        FILE *f = fopen(dump_file, "wb");
        if (!f || fwrite(pixels, 2, 320 * 240, f) != 320 * 240) exit(2);
        fclose(f);
    }
    now_ms += 66 + mix(frame + 200000) % 90;        /* never needs a wait */
    frame++;
}

#ifdef REFERENCE
uint8_t gfx_vbuffer[240][320];
uint16_t gfx_palette[256];

clock_t mock_clock(void) { return now_ms; }
int kb_IsDown(int key) { return script_key(key); }
void delay(unsigned ms) { now_ms += ms; }
void gfx_FillScreen(uint8_t c)
{
    for (int i = 0; i < 320 * 240; i++) gfx_vbuffer[0][i] = c;
}
void gfx_SwapDraw(void)
{
    static uint16_t out[320 * 240];
    static bool started;
    if (!started) { started = true; return; }       /* buffer clear at start */
    for (int i = 0; i < 320 * 240; i++) out[i] = gfx_palette[((uint8_t *)gfx_vbuffer)[i]];
    end_frame(out);
}
static void play(void) { loopGamePlay(); }
#else
static uint16_t surface[320 * 240];
static u32 mock_ticks(void) { return now_ms; }
static void mock_delay(u32 ms) { (void)ms; }    /* frames are always slow here */
static int mock_key(u16 key) { return script_key(key); }
static void mock_present(void) { end_frame(surface); }
static void mock_rows(u32 first, u32 rows)
{
    if (first + rows > 240) exit(3);
    end_frame(surface);
}
static u16 mock_poll(void) { return 0; }
static void play(void)
{
    static AppAPI table = {
        .fb = surface, .ticks = mock_ticks, .delay_ms = mock_delay,
        .key_down = mock_key, .present = mock_present, .present_rows = mock_rows,
        .poll_key = mock_poll, .api_version = EVO_API_VERSION,
    };
    api = &table;
    loop_game_play();
}
#endif

int main(int argc, char **argv)
{
    if (argc < 3) return 1;
    seed = (unsigned)atoi(argv[1]);
    frames = (unsigned)atoi(argv[2]);
    if (argc > 4) { dump_frame = atol(argv[3]); dump_file = argv[4]; }
    play();
    return 0;
}
