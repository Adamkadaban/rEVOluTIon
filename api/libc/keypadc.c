/* Evo implementation of the CE keypadc scan API. */
#include <keypadc.h>
#include "../evo_keys.h"
#include <evo_runtime.h>
#include "internal.h"

volatile uint8_t kb_Config;
static volatile uint8_t rows[8];

static EvoKeys keys;

/* Group g bit b is the CE's key code 1 + 8*(7-g) + b. */
void kb_Scan(void)
{
    if (__evo_show_screen) __evo_show_screen();
    evo_keys_scan(evo_api(), &keys);
    uint8_t next[8] = { 0 };
    for (unsigned key = 1; key <= 56; key++) {
        unsigned code = __evo_ce_key(key) - 1;
        if (evo_key_held(&keys, key)) next[7 - code / 8] |= (uint8_t)(1u << (code & 7));
    }
    for (unsigned g = 1; g < 8; g++) rows[g] = next[g];
}

kb_key_t kb_ScanGroup(uint8_t row)
{
    if (row >= 8u) return 0;
    kb_Scan();
    return rows[row];
}

uint8_t kb_AnyKey(void)
{
    kb_Scan();
    uint8_t any = 0;
    for (unsigned g = 1; g < 8; g++) any |= (uint8_t)rows[g];
    return any;
}

void kb_Reset(void)
{
    for (unsigned g = 0; g < 8; g++) rows[g] = 0;
    kb_Config = 0;
}

volatile uint8_t *kb_evo_data(void)
{
    unsigned mode = kb_Config & 3u;
    if (mode >= 2u) {
        kb_Scan();
        if (mode == 2u) kb_Config = (uint8_t)(kb_Config & ~3u);
    }
    return (volatile uint8_t *)&rows[0];
}
