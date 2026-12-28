/* Game Boy and Game Boy Color emulation, without sound output. */
#ifndef EVO_GB_H
#define EVO_GB_H

#include <stdint.h>

enum { GB_A = 1, GB_B = 2, GB_SELECT = 4, GB_START = 8,
       GB_RIGHT = 16, GB_LEFT = 32, GB_UP = 64, GB_DOWN = 128 };

enum { MAPPER_NONE, MAPPER_MBC1, MAPPER_MBC2, MAPPER_MBC3, MAPPER_MBC5 };

#define GB_W 160
#define GB_H 144
#define GB_WHITE 40                     /* an index in Gb.colors that is always white */
#define GB_FRAME_CYCLES 70224u
#define GB_BANK 0x4000u
#define GB_RAM_BANK 0x2000u
#define GB_STATE_VERSION 1              /* of GbState */

typedef struct {
    /* CPU, valid between frames */
    uint8_t a, f, b, c, d, e, h, l;
    uint16_t sp, pc;
    uint8_t ime, ei, halted, dbl;

    /* timing */
    uint32_t div;               /* CPU cycles; bits 8 to 15 are the DIV register */
    int32_t serial;             /* cycles until the transfer ends, 0 if idle */
    uint32_t dot, off, odd;     /* in the line; with the display off; half cycles */
    uint8_t mode, ly, stat_line, win_line, win_on, hblank_dma;
    uint8_t vram_bank, wram_bank, bcps, ocps;
    uint16_t dma_from, dma_to;

    /* cartridge */
    uint16_t rom_bank;
    uint8_t ram_bank, ram_on, mbc1_mode, rtc_latch;
    uint8_t rtc[5], rtc_shown[5];
    uint32_t rtc_cycles;
    uint8_t multi_open, multi_index;    /* the 2-in-1 cartridge, see gb.c */
    uint8_t multi_mask, multi_base, multi_ram;

    uint8_t palettes[128];      /* background, then sprites */
    uint8_t oam[160];
    uint8_t io[256];            /* FF00 to FFFF */
    uint8_t vram[0x4000];
    uint8_t wram[0x8000];
} GbState;

typedef struct Gb Gb;
struct Gb {
    GbState s;

    /* Pages of 4 KB. An entry plus the full address is the byte; 0: ask read_slow. */
    uintptr_t rmap[16], wmap[16];
    uint32_t pending, next;     /* cycles since the last sync, and until the next event */
    uint8_t frame;              /* a frame has ended */
    uint8_t color;              /* running as a Game Boy Color */
    uint8_t skip;               /* do not draw */
    uint8_t blank;              /* the display was off for the whole frame */
    uint8_t mapper, has_rtc, multicart;
    uint8_t buttons;            /* GB_A and so on, set by the caller */
    uint16_t rom_banks, ram_banks;
    uint8_t *ram;               /* ram_banks * 8 KB */
    uint32_t ram_written;       /* one bit for each bank, cleared by the caller */

    const uint8_t *(*rom)(Gb *gb, unsigned bank);       /* 16 KB */
    void (*line)(Gb *gb, unsigned y, const uint8_t *pixels);

    /* Pixels are indexes into this. The version changes with the colors. */
    uint16_t colors[128];
    uint32_t colors_version;
    uint16_t dmg[3][4];         /* RGB565 shades of background, sprites 0 and 1 */
};

/* Reads the header. Returns 0, or -1 if the cartridge type is not supported.
 * Set rom, line and multicart before. Afterwards set ram, then gb_reset. */
int gb_open(Gb *gb);
void gb_reset(Gb *gb);
void gb_run_frame(Gb *gb);
/* After loading s, or changing dmg. */
void gb_restore(Gb *gb);
void gb_recolor(Gb *gb);
/* The title of the running game, up to 16 characters. */
void gb_title(Gb *gb, char out[17]);
/* Move the cartridge's clock on. */
void gb_rtc_add(Gb *gb, uint32_t seconds);

#endif
