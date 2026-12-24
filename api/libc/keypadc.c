/* Evo implementation of the CE keypadc scan API. */
#include <keypadc.h>
#include <evo_runtime.h>

volatile uint8_t kb_Config;
static volatile uint8_t rows[8];

/* Evo matrix group g bit b is raw scancode 1 + 8*(7-g) + b (see key_down.S). */
static uint8_t scan_code(unsigned group, unsigned bit)
{
    return (uint8_t)(1u + 8u * (7u - group) + bit);
}

void kb_Scan(void)
{
    AppAPI *api = evo_api();
    int v5 = api->api_version >= 5u && api->key_down;

    for (unsigned g = 1; g < 8; g++) {
        unsigned v = 0;
        for (unsigned b = 0; b < 8; b++) {
            if (v5 && api->key_down(scan_code(g, b)))
                v |= 1u << b;
        }
        rows[g] = (uint8_t)v;
    }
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
