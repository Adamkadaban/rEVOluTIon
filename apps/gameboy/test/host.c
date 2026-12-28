/* Runs a ROM on a computer, to test the core.
 *
 *   cc -O2 -Isrc test/host.c src/gb.c -o host
 *   ./host ROM FRAMES [-k FRAME:BUTTON[:FRAMES]]... [-s FRAME:FILE.ppm]... [-l SAVE] [-w SAVE] [-m]
 *
 * Buttons are a, b, s (start), e (select), and u, d, l, r. -m turns on the 2-in-1
 * mapper. Prints what the ROM sends over the link cable, then a digest of all frames.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gb.h"

static uint8_t *rom, ram[16 * GB_RAM_BANK];
static uint16_t screen[GB_H * GB_W];
static Gb gb;

static const uint8_t *bank(Gb *g, unsigned n) { (void)g; return rom + n * GB_BANK; }
static void line(Gb *g, unsigned y, const uint8_t *p)
{
    for (int x = 0; x < GB_W; x++) screen[y * GB_W + x] = g->colors[p[x]];
}

static void save_screen(const char *name)
{
    FILE *f = fopen(name, "wb");
    fprintf(f, "P6 %d %d 255\n", GB_W, GB_H);
    for (int i = 0; i < GB_W * GB_H; i++) {
        unsigned c = screen[i], r = c >> 11, g = c >> 5 & 63, b = c & 31;
        fputc(r << 3 | r >> 2, f); fputc(g << 2 | g >> 4, f); fputc(b << 3 | b >> 2, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    static const char names[] = "abesrlud";
    static const uint16_t shades[4] = { 0xFFFF, 0xAD55, 0x52AA, 0x0000 };
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : 0;
    if (!f) return fprintf(stderr, "usage: host ROM FRAMES [options]\n"), 2;
    rom = malloc(8 << 20);
    memset(rom, 0xFF, 8 << 20);
    size_t size = fread(rom, 1, 8 << 20, f);
    fclose(f);
    unsigned frames = atoi(argv[2]), digest = 2166136261u;
    for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "-m")) gb.multicart = 1;
    gb.rom = bank;
    gb.line = line;
    gb.rom_banks = size < 0x8000 ? 2 : (size + GB_BANK - 1) / GB_BANK;
    if (gb_open(&gb)) return fprintf(stderr, "unsupported cartridge\n"), 2;
    gb.ram = ram;
    for (int p = 0; p < 3; p++) memcpy(gb.dmg[p], shades, sizeof shades);
    for (int i = 3; i + 1 < argc; i++) if (!strcmp(argv[i], "-l") && (f = fopen(argv[i + 1], "rb"))) {
        if (!fread(ram, 1, sizeof ram, f)) return 2;
        fclose(f);
    }
    gb_reset(&gb);
    for (unsigned n = 0; n < frames; n++) {
        gb.buttons = 0;
        for (int i = 3; i + 1 < argc; i++) if (!strcmp(argv[i], "-k")) {
            unsigned at, length = 6; char key;
            if (sscanf(argv[i + 1], "%u:%c:%u", &at, &key, &length) >= 2 && n >= at && n < at + length)
                gb.buttons |= 1u << (strchr(names, key) - names);
        }
        gb_run_frame(&gb);
        for (int i = 0; i < GB_W * GB_H; i++) digest = (digest ^ screen[i]) * 16777619u;
        for (int i = 3; i + 1 < argc; i++) if (!strcmp(argv[i], "-s")) {
            unsigned at; int used;
            if (sscanf(argv[i + 1], "%u:%n", &at, &used) == 1 && at == n) save_screen(argv[i + 1] + used);
        }
    }
    for (int i = 3; i + 1 < argc; i++) if (!strcmp(argv[i], "-w") && (f = fopen(argv[i + 1], "wb"))) {
        fwrite(ram, 1, gb.ram_banks * GB_RAM_BANK, f);
        fclose(f);
    }
    printf("regs %02x%02x%02x%02x%02x%02x digest %08x\n", gb.s.b, gb.s.c, gb.s.d, gb.s.e, gb.s.h, gb.s.l, digest);
    return 0;
}
