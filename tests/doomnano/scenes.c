/* Walks the whole port through intro, game, fades and quit on a mock AppAPI,
 * and saves chosen frames. usage: scenes OUT_PREFIX */
#include "doomnano.c"
#include <stdio.h>
#include <stdlib.h>

static u16 surface[320 * 240], shown[320 * 240];
static unsigned now_ms = 123456, presents;
static const char *prefix;

static void save(void)
{
    char name[512];
    snprintf(name, sizeof name, "%s%04u.raw", prefix, presents);
    FILE *f = fopen(name, "wb");
    if (!f) exit(2);
    fwrite(shown, 2, 320 * 240, f);
    fclose(f);
}
static void mock_rows(u32 first, u32 rows)
{
    if (first + rows > 240) exit(3);
    for (u32 i = first * 320; i < (first + rows) * 320; i++) shown[i] = surface[i];
    /* What is on screen must always equal the back buffer. */
    for (int i = 0; i < 320 * 240; i++) if (shown[i] != surface[i]) exit(4);
    presents++;
    now_ms += 30;
    if (presents == 2 || presents == 10 || presents == 18 || presents == 19 ||
        presents == 28 || presents == 70 || presents == 80 || presents == 180 ||
        presents == 208 || presents == 216) save();
}
static void mock_present(void) { mock_rows(0, 240); }
static u32 mock_ticks(void) { return now_ms; }
static void mock_delay(u32 ms) { now_ms += ms; }
static u16 mock_poll(void) { return 0; }
static int mock_key(u16 key)
{
    if (presents > 200) return key == K_CLEAR && now_ms % 7;
    if (presents < 18) return key == K_2ND;
    if (key == K_2ND) return presents == 69 || presents == 79;
    if (key == K_UP) return presents > 40 && presents < 78;
    return key == K_LEFT && presents > 90 && presents < 120;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    prefix = argv[1];
    static AppAPI table = {
        .fb = surface, .ticks = mock_ticks, .delay_ms = mock_delay,
        .key_down = mock_key, .present = mock_present, .present_rows = mock_rows,
        .poll_key = mock_poll, .api_version = EVO_API_VERSION,
    };
    int result = app_main(&table);
    printf("returned %d after %u presents, final frame %s\n", result, presents,
           shown[0] == 0 ? "black" : "NOT BLACK");
    return result;
}
