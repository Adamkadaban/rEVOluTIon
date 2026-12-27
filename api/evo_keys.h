#ifndef EVO_KEYS_H
#define EVO_KEYS_H

/* Held keys for games.
 *
 *     static EvoKeys keys;
 *     for (;;) {                               // once per frame
 *         evo_keys_scan(api, &keys);
 *         if (evo_key_pressed(&keys, K_CLEAR)) return 0;
 *         if (evo_key_held(&keys, K_LEFT)) x--;
 *         ...
 *     }
 *
 * The scan reads the key matrix, so any number of keys can be held. It also
 * empties the OS key queue. That has the presses that were over before this
 * frame and keys sent from a computer, which count as held for one scan.
 *
 * Do not mix it with api->poll_key() or api->wait_key() in the same loop. To go
 * from a scan loop to a menu that uses api->wait_key(), call evo_keys_settle()
 * first. The loop can go on scanning afterwards.
 */
#include "evo_api.h"

#define EVO_KEY_COUNT 65                /* raw scancodes 1 to 64 */

typedef struct {
    u32 now[2], before[2];              /* one bit for each scancode */
    u16 down_at[EVO_KEY_COUNT];         /* ticks when the matrix last had it down */
    u8 seen[EVO_KEY_COUNT];
    u8 clears, started;
    u8 quit;        /* 2nd+ON was pressed: the app should save and return */
} EvoKeys;

static inline int evo_keys_bit(const u32 *set, unsigned key)
{
    key--;
    return key < 64u ? (int)(set[key >> 5] >> (key & 31) & 1u) : 0;
}

/* The key is down now. */
static inline int evo_key_held(const EvoKeys *k, unsigned key)
{
    return evo_keys_bit(k->now, key);
}

/* The key went down, or up, since the scan before this one. */
static inline int evo_key_pressed(const EvoKeys *k, unsigned key)
{
    return evo_keys_bit(k->now, key) && !evo_keys_bit(k->before, key);
}

static inline int evo_key_released(const EvoKeys *k, unsigned key)
{
    return !evo_keys_bit(k->now, key) && evo_keys_bit(k->before, key);
}

static inline void evo_keys_scan(AppAPI *api, EvoKeys *k)
{
    u16 time = (u16)api->ticks();
    unsigned key, i;
    int clear_down;

    k->before[0] = k->now[0];
    k->before[1] = k->now[1];
    k->now[0] = k->now[1] = 0;
    for (key = 1; key < EVO_KEY_COUNT; key++) {
        if (api->key_down((u16)key)) {
            k->now[(key - 1) >> 5] |= 1u << ((key - 1) & 31);
            k->down_at[key] = time;
            k->seen[key] = 1;
        } else if ((u16)(time - k->down_at[key]) > 400u) {
            k->seen[key] = 0;           /* its events have all arrived */
        }
    }
    if (!k->started) {                  /* the key that started the app is not a press */
        k->started = 1;
        k->before[0] = k->now[0];
        k->before[1] = k->now[1];
    }
    clear_down = evo_key_held(k, K_CLEAR);
    for (i = 0; i < 8; i++) {
        key = api->poll_key();
        /* Once 2nd+ON is pressed, every poll returns CLEAR. */
        if (key != K_CLEAR || clear_down) k->clears = 0;
        else if (++k->clears >= 8) k->quit = 1;
        if (!key) break;
        if (key < EVO_KEY_COUNT && !k->seen[key]) {
            k->now[(key - 1) >> 5] |= 1u << ((key - 1) & 31);
            if (key != K_CLEAR) break;  /* one tap for each scan, in order */
        }
    }
}

/* Wait until all keys are up and empty the OS key queue. A scan can see a press
 * before the OS queues it, and api->wait_key() would then return it again. The
 * next scan is like the first: keys that are already down are not presses. */
static inline void evo_keys_settle(AppAPI *api, EvoKeys *k)
{
    unsigned quiet = 0, tries, key, i;
    k->started = k->clears = 0;
    for (tries = 0; quiet < 3 && tries < 200; tries++) {
        quiet++;
        for (key = 1; key < EVO_KEY_COUNT; key++) {
            if (api->key_down((u16)key)) quiet = 0;
            k->seen[key] = 0;
        }
        for (i = 0; i < 16 && api->poll_key(); i++) { }
        api->delay_ms(10);
    }
}

#endif
