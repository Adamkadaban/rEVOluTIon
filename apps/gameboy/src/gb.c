/* Game Boy and Game Boy Color emulation.
 *
 * Built for a small CPU: memory is read through a table of 4 KB pages, the timer
 * and display are only brought up to date when something can notice, and lines are
 * drawn eight pixels at a time. Memory accesses happen in the right machine cycle.
 */
#ifdef __arm__
#pragma GCC optimize ("O2")
#endif
#include <string.h>

#include "gb.h"

#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#define NOINLINE    __attribute__((noinline))

enum { IO_JOYP = 0x00, IO_SB, IO_SC, IO_DIV = 0x04, IO_TIMA, IO_TMA, IO_TAC, IO_IF = 0x0F,
       IO_NR52 = 0x26, IO_LCDC = 0x40, IO_STAT, IO_SCY, IO_SCX, IO_LY, IO_LYC, IO_DMA, IO_BGP,
       IO_OBP0, IO_OBP1, IO_WY, IO_WX, IO_KEY1 = 0x4D, IO_VBK = 0x4F, IO_HDMA1 = 0x51, IO_HDMA2,
       IO_HDMA3, IO_HDMA4, IO_HDMA5, IO_BCPS = 0x68, IO_BCPD, IO_OCPS, IO_OCPD, IO_SVBK = 0x70,
       IO_IE = 0xFF };
enum { INT_VBLANK = 1, INT_STAT = 2, INT_TIMER = 4, INT_SERIAL = 8 };

static const uint8_t timer_shift[4] = { 10, 4, 6, 8 };

static void sync(Gb *gb);

/* ---- Memory map ---- */

static void map(uintptr_t *table, unsigned page, unsigned pages, const uint8_t *data)
{
    for (unsigned i = 0; i < pages; i++)
        table[page + i] = data ? (uintptr_t)data - page * 0x1000u : 0;
}

/* The unlicensed "Pokemon Red-Blue 2-in-1" has an MBC3 behind another mapper. Writing
 * C0 to 0000 opens its registers: A000 selects one and A100 sets it.
 *   A1: size of the game - 1, in 32 KB     A2: bits 0-3 first bank of save RAM
 *   A3: start of the game, in 32 KB        A0: 80 locks it until the power goes off
 * Each game has its own 32 KB of save RAM. */
static unsigned rom_page(const Gb *gb, unsigned bank)
{
    if (gb->multicart) {
        unsigned mask = gb->s.multi_mask * 2u + 1;
        bank = (bank & mask) + gb->s.multi_base * 2u;
    }
    return bank % gb->rom_banks;
}

static unsigned ram_page(const Gb *gb, unsigned bank)
{
    if (gb->multicart) bank = (bank & 3) + (gb->s.multi_ram & 15);
    return bank % gb->ram_banks;
}

static void map_rom(Gb *gb)
{
    unsigned low = 0, high = gb->s.rom_bank;
    if (gb->mapper == MAPPER_MBC1) {
        high |= (unsigned)(gb->s.ram_bank & 3) << 5;
        if (gb->s.mbc1_mode) low = high & 0x60;
    }
    /* The high page last: it may be the only one that stays in a cache of banks. */
    map(gb->rmap, 0, 4, gb->rom(gb, rom_page(gb, low)));
    map(gb->rmap, 4, 4, gb->rom(gb, rom_page(gb, high)));
}

static void map_ram(Gb *gb)
{
    unsigned bank = gb->s.ram_bank;
    const uint8_t *data = 0;
    if (gb->mapper == MAPPER_MBC1 && !gb->s.mbc1_mode) bank = 0;
    if (gb->s.ram_on && gb->ram_banks && gb->mapper != MAPPER_MBC2 &&
        !(gb->mapper == MAPPER_MBC3 && bank >= 8))
        data = gb->ram + ram_page(gb, bank) * GB_RAM_BANK;
    map(gb->rmap, 0xA, 2, data);        /* writes are noted in write_slow */
}

static void map_internal(Gb *gb)
{
    GbState *s = &gb->s;
    uint8_t *vram = s->vram + s->vram_bank * 0x2000u;
    uint8_t *high = s->wram + (s->wram_bank ? s->wram_bank : 1) * 0x1000u;
    map(gb->rmap, 0x8, 2, vram);
    map(gb->wmap, 0x8, 2, vram);
    map(gb->rmap, 0xC, 1, s->wram);
    map(gb->wmap, 0xC, 1, s->wram);
    map(gb->rmap, 0xD, 1, high);
    map(gb->wmap, 0xD, 1, high);
    map(gb->rmap, 0xE, 1, s->wram);
    map(gb->wmap, 0xE, 1, s->wram);
}

static void cart_write(Gb *gb, unsigned addr, unsigned v)
{
    GbState *s = &gb->s;
    unsigned region = addr >> 13;

    switch (gb->mapper) {
    case MAPPER_NONE:
        return;
    case MAPPER_MBC1:
        if (region == 0) s->ram_on = (v & 15) == 10;
        else if (region == 1) s->rom_bank = v & 31 ? v & 31 : 1;
        else if (region == 2) s->ram_bank = v & 3;
        else s->mbc1_mode = v & 1;
        break;
    case MAPPER_MBC2:
        if (addr >= 0x4000) return;
        if (addr & 0x100) s->rom_bank = v & 15 ? v & 15 : 1;
        else s->ram_on = (v & 15) == 10;
        break;
    case MAPPER_MBC3:
        if (region == 0) {
            s->ram_on = (v & 15) == 10;
            if (gb->multicart && !(s->multi_open & 0x80)) s->multi_open = v == 0xC0;
        } else if (region == 1) {
            v &= gb->rom_banks > 128 ? 255 : 127;
            s->rom_bank = v ? v : 1;
        } else if (region == 2) {
            s->ram_bank = v & 15;
        } else {
            if (v == 1 && s->rtc_latch == 0) memcpy(s->rtc_shown, s->rtc, sizeof s->rtc);
            s->rtc_latch = v;
        }
        break;
    case MAPPER_MBC5:
        if (region == 0) s->ram_on = (v & 15) == 10;
        else if (addr < 0x3000) s->rom_bank = (s->rom_bank & 0x100) | v;
        else if (addr < 0x4000) s->rom_bank = (s->rom_bank & 0xFF) | (v & 1) << 8;
        else if (region == 2) s->ram_bank = v & 15;
        break;
    }
    if (region != 0 || gb->mapper == MAPPER_MBC2) map_rom(gb);
    map_ram(gb);
}

static void multi_write(Gb *gb, unsigned addr, unsigned v)
{
    GbState *s = &gb->s;
    if (!(addr & 0x100)) {
        s->multi_index = v;
        return;
    }
    if (s->multi_index == 0xA1) s->multi_mask = v;
    else if (s->multi_index == 0xA2) s->multi_ram = v;
    else if (s->multi_index == 0xA3) s->multi_base = v;
    else if (s->multi_index == 0xA0 && v == 0x80) s->multi_open = 0x80;
    else return;
    map_rom(gb);
    map_ram(gb);
}

static unsigned ram_read(Gb *gb, unsigned addr)
{
    GbState *s = &gb->s;
    if (!s->ram_on) return 0xFF;
    if (gb->mapper == MAPPER_MBC2) return gb->ram[addr & 0x1FF] | 0xF0;
    if (gb->mapper == MAPPER_MBC3 && gb->has_rtc && s->ram_bank >= 8 && s->ram_bank < 13)
        return s->rtc_shown[s->ram_bank - 8];
    return 0xFF;
}

static void ram_write(Gb *gb, unsigned addr, unsigned v)
{
    static const uint8_t rtc_bits[5] = { 0x3F, 0x3F, 0x1F, 0xFF, 0xC1 };
    GbState *s = &gb->s;
    if (s->multi_open == 1) {
        multi_write(gb, addr, v);
        return;
    }
    if (!s->ram_on) return;
    if (gb->mapper == MAPPER_MBC2) {
        gb->ram[addr & 0x1FF] = v & 15;
        gb->ram_written |= 1;
    } else if (gb->mapper == MAPPER_MBC3 && s->ram_bank >= 8) {
        if (gb->has_rtc && s->ram_bank < 13) {
            s->rtc[s->ram_bank - 8] = s->rtc_shown[s->ram_bank - 8] = v & rtc_bits[s->ram_bank - 8];
            if (s->ram_bank == 8) s->rtc_cycles = 0;
            gb->ram_written |= 1u << 31;
        }
    } else if (gb->rmap[0xA]) {
        *(uint8_t *)(gb->rmap[0xA] + addr) = v;
        gb->ram_written |= 1u << ((gb->rmap[0xA] + 0xA000 - (uintptr_t)gb->ram) / GB_RAM_BANK);
    }
}

/* A register that was set too high counts on to its last bit and starts again at 0,
 * without a carry. */
static int count_up(uint8_t *value, unsigned limit, unsigned mask)
{
    *value = (*value + 1) & mask;
    if (*value != limit) return 0;
    *value = 0;
    return 1;
}

void gb_rtc_add(Gb *gb, uint32_t seconds)
{
    uint8_t *r = gb->s.rtc;
    if (r[4] & 0x40) return;            /* stopped */
    for (; seconds; seconds--) {
        if (!count_up(&r[0], 60, 63) || !count_up(&r[1], 60, 63) || !count_up(&r[2], 24, 31)) continue;
        if (++r[3]) continue;
        if (r[4] & 1) r[4] |= 0x80;     /* more than 511 days */
        r[4] ^= 1;
    }
}

/* ---- Display ---- */

static uint16_t rgb565(unsigned c)      /* from the BGR555 of the Game Boy Color */
{
    unsigned g = c >> 5 & 31;
    return (c & 31) << 11 | (g << 1 | g >> 4) << 5 | (c >> 10 & 31);
}

void gb_recolor(Gb *gb)
{
    const GbState *s = &gb->s;
    if (gb->color) {
        for (unsigned i = 0; i < 64; i++)
            gb->colors[i] = rgb565(s->palettes[i * 2] | s->palettes[i * 2 + 1] << 8);
        gb->colors[GB_WHITE] = 0xFFFF;  /* sprites do not use color 0 */
    } else {
        static const uint8_t reg[3] = { IO_BGP, IO_OBP0, IO_OBP1 };
        static const uint8_t at[3] = { 0, 32, 36 };
        for (unsigned p = 0; p < 3; p++)
            for (unsigned i = 0; i < 4; i++)
                gb->colors[at[p] + i] = gb->dmg[p][s->io[reg[p]] >> (i * 2) & 3];
        gb->colors[GB_WHITE] = gb->dmg[0][0];
    }
    memcpy(gb->colors + 64, gb->colors, 64 * sizeof *gb->colors);
    gb->colors_version++;
}

/* Bits of a tile row to pixels, one byte each: left to right, and mirrored. */
static const uint32_t spread[16] = {
    0x00000000, 0x01000000, 0x00010000, 0x01010000, 0x00000100, 0x01000100, 0x00010100, 0x01010100,
    0x00000001, 0x01000001, 0x00010001, 0x01010001, 0x00000101, 0x01000101, 0x00010101, 0x01010101 };
static const uint32_t mirror[16] = {
    0x00000000, 0x00000001, 0x00000100, 0x00000101, 0x00010000, 0x00010001, 0x00010100, 0x00010101,
    0x01000000, 0x01000001, 0x01000100, 0x01000101, 0x01010000, 0x01010001, 0x01010100, 0x01010101 };

/* Draw tiles of one row of a tile map, starting at column x. */
static void draw_tiles(const Gb *gb, uint32_t *out, unsigned map_at, unsigned x, unsigned y,
                       unsigned tiles)
{
    const uint8_t *vram = gb->s.vram, *row = vram + map_at + (y >> 3) * 32;
    unsigned signed_ids = !(gb->s.io[IO_LCDC] & 0x10), color = gb->color;
    y = (y & 7) * 2;
    do {
        unsigned id = row[x], at = id * 16 + y;
        if (signed_ids && id < 128) at += 0x1000;
        if (!color) {
            unsigned lo = vram[at], hi = vram[at + 1];
            out[0] = spread[lo >> 4] | spread[hi >> 4] << 1;
            out[1] = spread[lo & 15] | spread[hi & 15] << 1;
        } else {
            unsigned attr = row[x + 0x2000];
            if (attr & 0x40) at ^= 14;
            if (attr & 0x08) at += 0x2000;
            unsigned lo = vram[at], hi = vram[at + 1];
            uint32_t base = ((attr & 7) << 2 | (attr & 0x80) >> 1) * 0x01010101u;
            if (attr & 0x20) {
                out[0] = mirror[lo & 15] | mirror[hi & 15] << 1 | base;
                out[1] = mirror[lo >> 4] | mirror[hi >> 4] << 1 | base;
            } else {
                out[0] = spread[lo >> 4] | spread[hi >> 4] << 1 | base;
                out[1] = spread[lo & 15] | spread[hi & 15] << 1 | base;
            }
        }
        out += 2;
        x = (x + 1) & 31;
    } while (--tiles);
}

static void draw_sprites(const Gb *gb, uint8_t *line, unsigned y)
{
    const uint8_t *oam = gb->s.oam, *found[10];
    unsigned lcdc = gb->s.io[IO_LCDC], height = lcdc & 4 ? 16 : 8, count = 0;

    for (const uint8_t *o = oam; o < oam + 160; o += 4) {
        if (y + 16 - o[0] >= height) continue;
        unsigned i = count++;
        if (!gb->color)                 /* leftmost first */
            for (; i && found[i - 1][1] > o[1]; i--) found[i] = found[i - 1];
        found[i] = o;
        if (count == 10) break;
    }
    if (!count) return;

    uint8_t drawn[GB_W + 16] = { 0 };   /* 8 more on each side */
    unsigned background_wins = !gb->color || (lcdc & 1);
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *o = found[i];
        unsigned x = o[1], attr = o[3], row = y + 16 - o[0];
        if (x == 0 || x >= 168) continue;
        if (attr & 0x40) row = height - 1 - row;
        unsigned at = (height == 16 ? o[2] & 0xFE : o[2]) * 16 + row * 2;
        unsigned color = 32 + (gb->color ? (attr & 7) << 2 : (attr & 0x10) >> 2);
        if (gb->color && (attr & 8)) at += 0x2000;
        unsigned lo = gb->s.vram[at], hi = gb->s.vram[at + 1];
        if (!(lo | hi)) continue;
        for (unsigned p = 0; p < 8; p++) {
            unsigned bit = attr & 0x20 ? p : 7 - p;
            unsigned c = (lo >> bit & 1) | (hi >> bit & 1) << 1, to = x + p;
            if (!c || drawn[to]) continue;
            drawn[to] = 1;
            if (to < 8 || to >= GB_W + 8) continue;
            unsigned under = line[to - 8];
            if (background_wins && (under & 3) && ((attr & 0x80) | (under & 0x40))) continue;
            line[to - 8] = color + c;
        }
    }
}

static NOINLINE void draw_line(Gb *gb)
{
    GbState *s = &gb->s;
    unsigned y = s->ly, lcdc = s->io[IO_LCDC], wx = s->io[IO_WX];
    uint32_t words[(GB_W + 16) / 4], window[(GB_W + 16) / 4];
    uint8_t *line = (uint8_t *)words;
    unsigned win = s->win_on && (lcdc & 0x20) && wx < 167 && (gb->color || (lcdc & 1));
    unsigned win_y = s->win_line;

    if (win) s->win_line++;
    if (gb->skip) return;
    if (gb->color || (lcdc & 1)) {
        if (!win || wx > 7) {
            unsigned scx = s->io[IO_SCX];
            draw_tiles(gb, words, lcdc & 8 ? 0x1C00 : 0x1800, scx >> 3, (y + s->io[IO_SCY]) & 255, 21);
            line += scx & 7;
        }
        if (win) {
            unsigned map_at = lcdc & 0x40 ? 0x1C00 : 0x1800;
            unsigned x = wx < 7 ? 0 : wx - 7, hidden = wx < 7 ? 7 - wx : 0;
            draw_tiles(gb, window, map_at, 0, win_y, (GB_W - x + hidden + 7) / 8);
            memcpy(line + x, (uint8_t *)window + hidden, GB_W - x);
        }
    } else {
        memset(line, GB_WHITE, GB_W);
    }
    if (lcdc & 2) draw_sprites(gb, line, y);
    gb->line(gb, y, line);
}

static void update_stat(Gb *gb)
{
    GbState *s = &gb->s;
    unsigned enable = s->io[IO_STAT], same = s->ly == s->io[IO_LYC];
    unsigned line = (same && (enable & 0x40)) || (s->mode == 0 && (enable & 8)) ||
                    (s->mode == 2 && (enable & 0x20)) ||
                    (s->mode == 1 && ((enable & 0x10) || (s->ly == 144 && (enable & 0x20))));
    if (line && !s->stat_line) s->io[IO_IF] |= INT_STAT;
    s->stat_line = line;
}

static unsigned read_slow(Gb *gb, unsigned addr);

static unsigned bus_read(Gb *gb, unsigned addr)
{
    return gb->rmap[addr >> 12] ? *(const uint8_t *)(gb->rmap[addr >> 12] + addr) : read_slow(gb, addr);
}

static void copy_vram_block(Gb *gb)
{
    GbState *s = &gb->s;
    uint8_t *to = s->vram + s->vram_bank * 0x2000u + (s->dma_to & 0x1FF0);
    for (unsigned i = 0; i < 16; i++) to[i] = bus_read(gb, (s->dma_from + i) & 0xFFFF);
    s->dma_from += 16;
    s->dma_to += 16;
    s->io[IO_HDMA5]--;                  /* FF once all are done */
}

/* The display enters its next mode. */
static void next_mode(Gb *gb)
{
    GbState *s = &gb->s;
    if (s->mode == 2) {
        s->mode = 3;
        if (s->io[IO_WY] == s->ly) s->win_on = 1;
        draw_line(gb);
    } else if (s->mode == 3) {
        s->mode = 0;
        if (s->hblank_dma) {
            copy_vram_block(gb);
            gb->pending += 32u << s->dbl;
            if (s->io[IO_HDMA5] == 0xFF) s->hblank_dma = 0;
        }
    } else {
        s->dot -= 456;
        if (++s->ly == 144) {
            s->mode = 1;
            s->io[IO_IF] |= INT_VBLANK;
            gb->frame = 1;
        } else if (s->ly == 154) {
            s->ly = 0;
            s->mode = 2;
            s->win_line = s->win_on = 0;
        } else if (s->ly < 144) {
            s->mode = 2;
        }
    }
    update_stat(gb);
}

static const uint16_t mode_end[4] = { 456, 456, 80, 252 };

/* Bring the timer, serial port and display up to date, and find the next event. */
static NOINLINE void sync(Gb *gb)
{
    GbState *s = &gb->s;
    uint32_t cycles = gb->pending, next = GB_FRAME_CYCLES;
    unsigned tac = s->io[IO_TAC];
    gb->pending = 0;

    uint32_t before = s->div;
    s->div = (before + cycles) & 0xFFFF;
    if (tac & 4) {
        unsigned shift = timer_shift[tac & 3];
        uint32_t count = s->io[IO_TIMA] + ((before + cycles) >> shift) - (before >> shift);
        while (count > 255) {
            count = count - 256 + s->io[IO_TMA];
            s->io[IO_IF] |= INT_TIMER;
        }
        s->io[IO_TIMA] = count;
        next = ((256 - count) << shift) - (s->div & ((1u << shift) - 1));
    }
    if (s->serial) {
        s->serial -= (int32_t)cycles;
        if (s->serial <= 0) {           /* nothing is connected */
            s->serial = 0;
            s->io[IO_SB] = 0xFF;
            s->io[IO_SC] &= 0x7F;
            s->io[IO_IF] |= INT_SERIAL;
        } else if ((uint32_t)s->serial < next) {
            next = s->serial;
        }
    }

    if (s->dbl) {
        cycles += s->odd;
        s->odd = cycles & 1;
        cycles >>= 1;
    }
    if (gb->has_rtc && !(s->rtc[4] & 0x40)) {
        s->rtc_cycles += cycles;
        while (s->rtc_cycles >= 4194304) {
            s->rtc_cycles -= 4194304;
            gb_rtc_add(gb, 1);
        }
    }
    uint32_t wait;
    if (s->io[IO_LCDC] & 0x80) {
        s->dot += cycles;
        while (s->dot >= mode_end[s->mode]) next_mode(gb);
        wait = mode_end[s->mode] - s->dot;
    } else {
        s->off += cycles;
        if (s->off >= GB_FRAME_CYCLES) {
            s->off -= GB_FRAME_CYCLES;
            gb->frame = gb->blank = 1;
        }
        wait = GB_FRAME_CYCLES - s->off;
    }
    wait <<= s->dbl;
    gb->next = wait < next ? wait : next;
    if (gb->frame || (s->ime && (s->io[IO_IF] & s->io[IO_IE] & 31))) gb->next = 0;
}

/* ---- Registers ---- */

static unsigned read_slow(Gb *gb, unsigned addr)
{
    /* What reads as 1 in FF10 to FF2F. */
    static const uint8_t sound_bits[32] = {
        0x80, 0x3F, 0x00, 0xFF, 0xBF, 0xFF, 0x3F, 0x00, 0xFF, 0xBF, 0x7F, 0xFF, 0x9F, 0xFF, 0xBF, 0xFF,
        0xFF, 0x00, 0x00, 0xBF, 0x00, 0x00, 0x70, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    GbState *s = &gb->s;

    if (addr < 0xC000) return ram_read(gb, addr);
    if (addr < 0xFE00) return s->wram[(s->wram_bank ? s->wram_bank : 1) * 0x1000 + (addr & 0xFFF)];
    if (addr < 0xFEA0) return s->oam[addr & 0xFF];
    if (addr < 0xFF00) return 0;
    unsigned reg = addr & 0xFF, v = s->io[reg];
    if (reg >= 0x80) return v;
    sync(gb);
    if (reg >= 0x10 && reg < 0x30) return s->io[reg] | sound_bits[reg - 0x10];
    switch (reg) {
    case IO_JOYP: {
        unsigned up = 15;
        if (!(v & 0x10)) up &= ~(gb->buttons >> 4);
        if (!(v & 0x20)) up &= ~gb->buttons;
        return 0xC0 | (v & 0x30) | (up & 15);
    }
    case IO_SC: return s->io[reg] | (gb->color ? 0x7C : 0x7E);
    case IO_DIV: return s->div >> 8;
    case IO_TAC: return v | 0xF8;
    case IO_IF: return s->io[reg] | 0xE0;
    case IO_STAT:
        if (!(s->io[IO_LCDC] & 0x80)) return 0x80 | (v & 0x78);
        return 0x80 | (v & 0x78) | (s->ly == s->io[IO_LYC]) << 2 | s->mode;
    case IO_LY: return s->ly;
    case IO_SB: case IO_TIMA: return s->io[reg];
    case IO_TMA: case IO_LCDC: case IO_SCY: case IO_SCX: case IO_LYC: case IO_DMA:
    case IO_BGP: case IO_OBP0: case IO_OBP1: case IO_WY: case IO_WX: return v;
    }
    if (reg >= 0x30 && reg < 0x40) return v;
    if (gb->color) switch (reg) {
    case IO_KEY1: return s->dbl << 7 | (v & 1) | 0x7E;
    case IO_VBK: return s->vram_bank | 0xFE;
    case IO_HDMA5: return s->hblank_dma ? s->io[reg] & 0x7F : s->io[reg] | 0x80;
    case IO_BCPS: return s->bcps | 0x40;
    case IO_BCPD: return s->palettes[s->bcps & 63];
    case IO_OCPS: return s->ocps | 0x40;
    case IO_OCPD: return s->palettes[64 + (s->ocps & 63)];
    case IO_SVBK: return s->wram_bank | 0xF8;
    }
    return 0xFF;
}

static void set_lcdc(Gb *gb, unsigned v)
{
    GbState *s = &gb->s;
    unsigned was = s->io[IO_LCDC];
    s->io[IO_LCDC] = v;
    if (!((was ^ v) & 0x80)) return;
    s->ly = s->dot = s->off = 0;
    s->win_line = s->win_on = 0;
    s->mode = v & 0x80 ? 2 : 0;
    if (v & 0x80) s->dot = 4;
    s->stat_line = 0;
    if (v & 0x80 && s->io[IO_LYC] == 0) update_stat(gb);
}

static void write_palette(Gb *gb, uint8_t *index, unsigned at, unsigned v)
{
    gb->s.palettes[at + (*index & 63)] = v;
    if (*index & 0x80) *index = 0x80 | ((*index + 1) & 63);
    gb_recolor(gb);
}

static void write_slow(Gb *gb, unsigned addr, unsigned v)
{
    GbState *s = &gb->s;

    if (addr < 0x8000) {
        cart_write(gb, addr, v);
        return;
    }
    if (addr < 0xC000) {
        ram_write(gb, addr, v);
        return;
    }
    if (addr < 0xFE00) {
        s->wram[(s->wram_bank ? s->wram_bank : 1) * 0x1000 + (addr & 0xFFF)] = v;
        return;
    }
    if (addr < 0xFF00) {
        if (addr < 0xFEA0) s->oam[addr & 0xFF] = v;
        return;
    }
    unsigned reg = addr & 0xFF;
    if (reg >= 0x80 && reg != IO_IE) {
        s->io[reg] = v;
        return;
    }
    sync(gb);
    gb->next = 0;                       /* look for interrupts and events again */
    switch (reg) {
    case IO_SC:
        s->io[reg] = v & (gb->color ? 0x83 : 0x81);
        s->serial = (v & 0x81) == 0x81 ? (gb->color && (v & 2) ? 128 : 4096) : 0;
        return;
    case IO_DIV:
        /* The timer counts when a bit of the divider falls. */
        if ((s->io[IO_TAC] & 4) && (s->div >> (timer_shift[s->io[IO_TAC] & 3] - 1) & 1) &&
            ++s->io[IO_TIMA] == 0) {
            s->io[IO_TIMA] = s->io[IO_TMA];
            s->io[IO_IF] |= INT_TIMER;
        }
        s->div = 0;
        return;
    case IO_LCDC: set_lcdc(gb, v); return;
    case IO_STAT:
        s->io[reg] = v & 0x78;
        if (s->io[IO_LCDC] & 0x80) update_stat(gb);
        return;
    case IO_LY: return;
    case IO_LYC:
        s->io[reg] = v;
        if (s->io[IO_LCDC] & 0x80) update_stat(gb);
        return;
    case IO_WY:
        s->io[reg] = v;
        if (s->mode == 3 && v == s->ly) s->win_on = 1;
        return;
    case IO_DMA:
        s->io[reg] = v;
        if (v >= 0xFE) v -= 0x20;
        for (unsigned i = 0; i < 160; i++) s->oam[i] = bus_read(gb, v << 8 | i);
        return;
    case IO_BGP: case IO_OBP0: case IO_OBP1:
        if (s->io[reg] == v) return;
        s->io[reg] = v;
        if (!gb->color) gb_recolor(gb);
        return;
    case IO_NR52:
        if (!(v & 0x80)) memset(s->io + 0x10, 0, 0x16);
        s->io[reg] = v & 0x80;
        return;
    }
    if (reg >= 0x10 && reg < IO_NR52 && !(s->io[IO_NR52] & 0x80)) return;
    if (gb->color) switch (reg) {
    case IO_VBK: s->vram_bank = v & 1; map_internal(gb); return;
    case IO_SVBK: s->wram_bank = v & 7; map_internal(gb); return;
    case IO_HDMA1: s->dma_from = (s->dma_from & 0xFF) | v << 8; return;
    case IO_HDMA2: s->dma_from = (s->dma_from & 0xFF00) | (v & 0xF0); return;
    case IO_HDMA3: s->dma_to = (s->dma_to & 0xFF) | (v & 0x1F) << 8; return;
    case IO_HDMA4: s->dma_to = (s->dma_to & 0xFF00) | (v & 0xF0); return;
    case IO_HDMA5:
        if (s->hblank_dma && !(v & 0x80)) {
            s->hblank_dma = 0;
            return;
        }
        s->io[reg] = v & 0x7F;
        s->hblank_dma = v >> 7;
        if (!s->hblank_dma) {
            gb->pending += ((v & 0x7F) + 1) * (32u << s->dbl);
            do copy_vram_block(gb); while (s->io[reg] != 0xFF);
        }
        return;
    case IO_BCPS: s->bcps = v & 0xBF; return;
    case IO_OCPS: s->ocps = v & 0xBF; return;
    case IO_BCPD: write_palette(gb, &s->bcps, 0, v); return;
    case IO_OCPD: write_palette(gb, &s->ocps, 64, v); return;
    }
    s->io[reg] = v;
}

/* ---- CPU ---- */

/* Every memory access takes 4 cycles and happens at their end. */
#define TICK() (cycles += 4)
#define SLOW(call) (gb->pending = cycles, call, cycles = gb->pending, limit = gb->next)

#define READ(out, address) do { \
        unsigned a_ = (address); \
        uintptr_t p_ = gb->rmap[a_ >> 12]; \
        TICK(); \
        if (LIKELY(p_)) out = *(const uint8_t *)(p_ + a_); \
        else if (a_ >= 0xFF80) out = gb->s.io[a_ & 0xFF]; \
        else SLOW(out = read_slow(gb, a_)); \
    } while (0)
#define WRITE(address, value) do { \
        unsigned a_ = (address), v_ = (value); \
        uintptr_t p_ = gb->wmap[a_ >> 12]; \
        TICK(); \
        if (LIKELY(p_)) *(uint8_t *)(p_ + a_) = v_; \
        else if (a_ >= 0xFF80 && a_ != 0xFFFF) gb->s.io[a_ & 0xFF] = v_; \
        else SLOW(write_slow(gb, a_, v_)); \
    } while (0)
/* Code is in ROM or RAM; only the last page is not in the map. */
#define FETCH(out) do { READ(out, pc); pc = (pc + 1) & 0xFFFF; } while (0)
#define FETCH16(out) do { unsigned l_, h_; FETCH(l_); FETCH(h_); out = l_ | h_ << 8; } while (0)
#define PUSH(value) do { \
        unsigned w_ = (value); \
        sp = (sp - 1) & 0xFFFF; WRITE(sp, w_ >> 8); \
        sp = (sp - 1) & 0xFFFF; WRITE(sp, w_ & 0xFF); \
    } while (0)
#define POP(out) do { \
        unsigned l_, h_; \
        READ(l_, sp); sp = (sp + 1) & 0xFFFF; \
        READ(h_, sp); sp = (sp + 1) & 0xFFFF; \
        out = l_ | h_ << 8; \
    } while (0)

#define BC (b << 8 | c)
#define DE (d << 8 | e)
#define HL (h << 8 | l)
#define SET(hi, lo, value) do { unsigned s_ = (value); hi = s_ >> 8 & 0xFF; lo = s_ & 0xFF; } while (0)

/* Flags are kept as: Z is set if zero is 0, H is bit 4 of half, N and C are 0 or 1. */
#define FLAGS() ((zero == 0) << 7 | negative << 6 | (half >> 4 & 1) << 5 | carry << 4)
#define SET_FLAGS(value) do { \
        unsigned f_ = (value); \
        zero = ~f_ & 0x80; negative = f_ >> 6 & 1; half = f_ >> 1 & 0x10; carry = f_ >> 4 & 1; \
    } while (0)

#define ADD(value, with) do { \
        unsigned x_ = (value), r_ = a + x_ + (with); \
        half = a ^ x_ ^ r_; carry = r_ >> 8; zero = a = r_ & 0xFF; negative = 0; \
    } while (0)
#define COMPARE(value, with, keep) do { \
        unsigned x_ = (value), r_ = a - x_ - (with); \
        half = a ^ x_ ^ r_; carry = r_ >> 31; zero = r_ & 0xFF; negative = 1; \
        if (keep) a = zero; \
    } while (0)
#define LOGIC(result, half_) do { zero = a = (result); half = half_; negative = carry = 0; } while (0)
#define INC(r) do { unsigned r_ = r + 1; half = r ^ 1 ^ r_; zero = r = r_ & 0xFF; negative = 0; } while (0)
#define DEC(r) do { unsigned r_ = r - 1; half = r ^ 1 ^ r_; zero = r = r_ & 0xFF; negative = 1; } while (0)
#define ADD_HL(value) do { \
        unsigned x_ = (value), y_ = HL, r_ = x_ + y_; \
        half = (x_ ^ y_ ^ r_) >> 8; half = half << 1; \
        carry = r_ >> 16; negative = 0; SET(h, l, r_); TICK(); \
    } while (0)

#define JR(condition) do { \
        unsigned o_; FETCH(o_); \
        if (condition) { pc = (pc + (int8_t)o_) & 0xFFFF; TICK(); } \
    } while (0)
#define JP(condition) do { unsigned t_; FETCH16(t_); if (condition) { pc = t_; TICK(); } } while (0)
#define CALL(condition) do { \
        unsigned t_; FETCH16(t_); \
        if (condition) { TICK(); PUSH(pc); pc = t_; } \
    } while (0)
#define RET() do { POP(pc); TICK(); } while (0)
#define RST(to) do { TICK(); PUSH(pc); pc = to; } while (0)

/* One operation for all eight operands, in the order of the opcodes. */
#define FOR_OPERANDS(first, DO) \
    case first: { DO(b); break; } \
    case first + 1: { DO(c); break; } \
    case first + 2: { DO(d); break; } \
    case first + 3: { DO(e); break; } \
    case first + 4: { DO(h); break; } \
    case first + 5: { DO(l); break; } \
    case first + 6: { unsigned m; READ(m, HL); DO(m); break; } \
    case first + 7: { DO(a); break; }

void gb_run_frame(Gb *gb)
{
    GbState *s = &gb->s;
    unsigned a = s->a, b = s->b, c = s->c, d = s->d, e = s->e, h = s->h, l = s->l;
    unsigned sp = s->sp, pc = s->pc, op;
    unsigned zero, half, negative, carry;
    uint32_t cycles = gb->pending, limit = 0;

    SET_FLAGS(s->f);
    gb->frame = gb->blank = 0;
    gb->next = 0;
    if (s->halted) goto halt;

    for (;;) {
        FETCH(op);
execute:
        switch (op) {
        case 0x00: break;
        case 0x01: { unsigned v; FETCH16(v); SET(b, c, v); break; }
        case 0x11: { unsigned v; FETCH16(v); SET(d, e, v); break; }
        case 0x21: { unsigned v; FETCH16(v); SET(h, l, v); break; }
        case 0x31: FETCH16(sp); break;
        case 0x02: WRITE(BC, a); break;
        case 0x12: WRITE(DE, a); break;
        case 0x22: { unsigned t = HL; WRITE(t, a); SET(h, l, t + 1); break; }
        case 0x32: { unsigned t = HL; WRITE(t, a); SET(h, l, t - 1); break; }
        case 0x0A: READ(a, BC); break;
        case 0x1A: READ(a, DE); break;
        case 0x2A: { unsigned t = HL; READ(a, t); SET(h, l, t + 1); break; }
        case 0x3A: { unsigned t = HL; READ(a, t); SET(h, l, t - 1); break; }
        case 0x03: { unsigned t = BC + 1; SET(b, c, t); TICK(); break; }
        case 0x13: { unsigned t = DE + 1; SET(d, e, t); TICK(); break; }
        case 0x23: { unsigned t = HL + 1; SET(h, l, t); TICK(); break; }
        case 0x33: sp = (sp + 1) & 0xFFFF; TICK(); break;
        case 0x0B: { unsigned t = BC - 1; SET(b, c, t); TICK(); break; }
        case 0x1B: { unsigned t = DE - 1; SET(d, e, t); TICK(); break; }
        case 0x2B: { unsigned t = HL - 1; SET(h, l, t); TICK(); break; }
        case 0x3B: sp = (sp - 1) & 0xFFFF; TICK(); break;
        case 0x04: INC(b); break;
        case 0x0C: INC(c); break;
        case 0x14: INC(d); break;
        case 0x1C: INC(e); break;
        case 0x24: INC(h); break;
        case 0x2C: INC(l); break;
        case 0x34: { unsigned m; READ(m, HL); INC(m); WRITE(HL, m); break; }
        case 0x3C: INC(a); break;
        case 0x05: DEC(b); break;
        case 0x0D: DEC(c); break;
        case 0x15: DEC(d); break;
        case 0x1D: DEC(e); break;
        case 0x25: DEC(h); break;
        case 0x2D: DEC(l); break;
        case 0x35: { unsigned m; READ(m, HL); DEC(m); WRITE(HL, m); break; }
        case 0x3D: DEC(a); break;
        case 0x06: FETCH(b); break;
        case 0x0E: FETCH(c); break;
        case 0x16: FETCH(d); break;
        case 0x1E: FETCH(e); break;
        case 0x26: FETCH(h); break;
        case 0x2E: FETCH(l); break;
        case 0x36: { unsigned m; FETCH(m); WRITE(HL, m); break; }
        case 0x3E: FETCH(a); break;
        case 0x07: carry = a >> 7; a = (a << 1 | carry) & 0xFF; zero = 1; half = negative = 0; break;
        case 0x0F: carry = a & 1; a = a >> 1 | carry << 7; zero = 1; half = negative = 0; break;
        case 0x17: a = a << 1 | carry; carry = a >> 8; a &= 0xFF; zero = 1; half = negative = 0; break;
        case 0x1F: a |= carry << 8; carry = a & 1; a >>= 1; zero = 1; half = negative = 0; break;
        case 0x08: { unsigned t; FETCH16(t); WRITE(t, sp & 0xFF); WRITE((t + 1) & 0xFFFF, sp >> 8); break; }
        case 0x09: ADD_HL(BC); break;
        case 0x19: ADD_HL(DE); break;
        case 0x29: ADD_HL(HL); break;
        case 0x39: ADD_HL(sp); break;
        case 0x10:                      /* STOP changes the speed */
            FETCH(op);
            if (gb->color && (s->io[IO_KEY1] & 1)) {
                gb->pending = cycles;
                sync(gb);
                s->dbl ^= 1;
                s->io[IO_KEY1] = 0;
                s->div = s->odd = 0;
                cycles = limit = 0;
            }
            break;
        case 0x18: JR(1); break;
        case 0x20: JR(zero); break;
        case 0x28: JR(!zero); break;
        case 0x30: JR(!carry); break;
        case 0x38: JR(carry); break;
        case 0x27: {
            unsigned fix = 0;
            if ((half & 0x10) || (!negative && (a & 15) > 9)) fix = 6;
            if (carry || (!negative && a > 0x99)) { fix |= 0x60; carry = 1; }
            zero = a = (negative ? a - fix : a + fix) & 0xFF;
            half = 0;
            break;
        }
        case 0x2F: a ^= 0xFF; half = 0x10; negative = 1; break;
        case 0x37: carry = 1; half = negative = 0; break;
        case 0x3F: carry ^= 1; half = negative = 0; break;

#define TO_B(v) b = v
#define TO_C(v) c = v
#define TO_D(v) d = v
#define TO_E(v) e = v
#define TO_H(v) h = v
#define TO_L(v) l = v
#define TO_A(v) a = v
        FOR_OPERANDS(0x40, TO_B)
        FOR_OPERANDS(0x48, TO_C)
        FOR_OPERANDS(0x50, TO_D)
        FOR_OPERANDS(0x58, TO_E)
        FOR_OPERANDS(0x60, TO_H)
        FOR_OPERANDS(0x68, TO_L)
        FOR_OPERANDS(0x78, TO_A)
        case 0x70: WRITE(HL, b); break;
        case 0x71: WRITE(HL, c); break;
        case 0x72: WRITE(HL, d); break;
        case 0x73: WRITE(HL, e); break;
        case 0x74: WRITE(HL, h); break;
        case 0x75: WRITE(HL, l); break;
        case 0x77: WRITE(HL, a); break;

#define DO_ADD(v) ADD(v, 0)
#define DO_ADC(v) ADD(v, carry)
#define DO_SUB(v) COMPARE(v, 0, 1)
#define DO_SBC(v) COMPARE(v, carry, 1)
#define DO_AND(v) LOGIC(a & v, 0x10)
#define DO_XOR(v) LOGIC(a ^ v, 0)
#define DO_OR(v)  LOGIC(a | v, 0)
#define DO_CP(v)  COMPARE(v, 0, 0)
        FOR_OPERANDS(0x80, DO_ADD)
        FOR_OPERANDS(0x88, DO_ADC)
        FOR_OPERANDS(0x90, DO_SUB)
        FOR_OPERANDS(0x98, DO_SBC)
        FOR_OPERANDS(0xA0, DO_AND)
        FOR_OPERANDS(0xA8, DO_XOR)
        FOR_OPERANDS(0xB0, DO_OR)
        FOR_OPERANDS(0xB8, DO_CP)
        case 0xC6: { unsigned m; FETCH(m); DO_ADD(m); break; }
        case 0xCE: { unsigned m; FETCH(m); DO_ADC(m); break; }
        case 0xD6: { unsigned m; FETCH(m); DO_SUB(m); break; }
        case 0xDE: { unsigned m; FETCH(m); DO_SBC(m); break; }
        case 0xE6: { unsigned m; FETCH(m); DO_AND(m); break; }
        case 0xEE: { unsigned m; FETCH(m); DO_XOR(m); break; }
        case 0xF6: { unsigned m; FETCH(m); DO_OR(m); break; }
        case 0xFE: { unsigned m; FETCH(m); DO_CP(m); break; }

        case 0xC0: TICK(); if (zero) RET(); break;
        case 0xC8: TICK(); if (!zero) RET(); break;
        case 0xD0: TICK(); if (!carry) RET(); break;
        case 0xD8: TICK(); if (carry) RET(); break;
        case 0xC9: RET(); break;
        case 0xD9: RET(); s->ime = 1; limit = 0; break;
        case 0xC1: { unsigned v; POP(v); SET(b, c, v); break; }
        case 0xD1: { unsigned v; POP(v); SET(d, e, v); break; }
        case 0xE1: { unsigned v; POP(v); SET(h, l, v); break; }
        case 0xF1: { unsigned v; POP(v); a = v >> 8; SET_FLAGS(v); break; }
        case 0xC5: TICK(); PUSH(BC); break;
        case 0xD5: TICK(); PUSH(DE); break;
        case 0xE5: TICK(); PUSH(HL); break;
        case 0xF5: { unsigned v = a << 8 | FLAGS(); TICK(); PUSH(v); break; }
        case 0xC2: JP(zero); break;
        case 0xC3: JP(1); break;
        case 0xCA: JP(!zero); break;
        case 0xD2: JP(!carry); break;
        case 0xDA: JP(carry); break;
        case 0xE9: pc = HL; break;
        case 0xC4: CALL(zero); break;
        case 0xCC: CALL(!zero); break;
        case 0xCD: CALL(1); break;
        case 0xD4: CALL(!carry); break;
        case 0xDC: CALL(carry); break;
        case 0xC7: RST(0x00); break;
        case 0xCF: RST(0x08); break;
        case 0xD7: RST(0x10); break;
        case 0xDF: RST(0x18); break;
        case 0xE7: RST(0x20); break;
        case 0xEF: RST(0x28); break;
        case 0xF7: RST(0x30); break;
        case 0xFF: RST(0x38); break;

        case 0xE0: { unsigned t; FETCH(t); WRITE(0xFF00 | t, a); break; }
        case 0xF0: { unsigned t; FETCH(t); READ(a, 0xFF00 | t); break; }
        case 0xE2: WRITE(0xFF00 | c, a); break;
        case 0xF2: READ(a, 0xFF00 | c); break;
        case 0xEA: { unsigned t; FETCH16(t); WRITE(t, a); break; }
        case 0xFA: { unsigned t; FETCH16(t); READ(a, t); break; }
        case 0xE8: case 0xF8: {
            unsigned o; FETCH(o);
            unsigned r = sp + (unsigned)(int8_t)o;
            half = sp ^ o ^ r;
            carry = ((sp & 0xFF) + o) >> 8;
            zero = 1;
            negative = 0;
            TICK();
            if (op == 0xE8) { sp = r & 0xFFFF; TICK(); }
            else SET(h, l, r);
            break;
        }
        case 0xF9: sp = HL; TICK(); break;
        case 0xF3: s->ime = s->ei = 0; break;
        case 0xFB: if (!s->ime && !s->ei) { s->ei = 1; limit = 0; } break;

        case 0xCB: {
            unsigned v, bit;
            FETCH(op);
            switch (op & 7) {
            case 0: v = b; break;
            case 1: v = c; break;
            case 2: v = d; break;
            case 3: v = e; break;
            case 4: v = h; break;
            case 5: v = l; break;
            case 6: READ(v, HL); break;
            default: v = a; break;
            }
            bit = op >> 3 & 7;
            if (op >> 6 == 1) {
                zero = v >> bit & 1;
                half = 0x10;
                negative = 0;
                break;
            }
            if (op >> 6 == 2) v &= ~(1u << bit);
            else if (op >> 6 == 3) v |= 1u << bit;
            else {
                switch (bit) {
                case 0: carry = v >> 7; v = (v << 1 | carry) & 0xFF; break;
                case 1: carry = v & 1; v = v >> 1 | carry << 7; break;
                case 2: v = v << 1 | carry; carry = v >> 8; v &= 0xFF; break;
                case 3: v |= carry << 8; carry = v & 1; v >>= 1; break;
                case 4: carry = v >> 7; v = v << 1 & 0xFF; break;
                case 5: carry = v & 1; v = v >> 1 | (v & 0x80); break;
                case 6: carry = 0; v = v >> 4 | (v & 15) << 4; break;
                case 7: carry = v & 1; v >>= 1; break;
                }
                zero = v;
                half = negative = 0;
            }
            switch (op & 7) {
            case 0: b = v; break;
            case 1: c = v; break;
            case 2: d = v; break;
            case 3: e = v; break;
            case 4: h = v; break;
            case 5: l = v; break;
            case 6: WRITE(HL, v); break;
            default: a = v; break;
            }
            break;
        }

        case 0x76:
            if (s->ei) { s->ei = 0; s->ime = 1; }
            gb->pending = cycles;
            sync(gb);
            cycles = gb->pending;
            if (!s->ime && (s->io[IO_IF] & s->io[IO_IE] & 31)) {
                READ(op, pc);           /* the next byte is read twice */
                limit = 0;
                goto execute;
            }
            s->halted = 1;
halt:
            while (!(s->io[IO_IF] & s->io[IO_IE] & 31)) {
                if (gb->frame) goto done;
                gb->pending = gb->next > cycles ? gb->next : cycles;
                sync(gb);
                cycles = gb->pending;
            }
            s->halted = 0;
            limit = 0;
            break;

        default:                        /* no such instruction: the CPU hangs */
            pc = (pc - 1) & 0xFFFF;
            s->ime = 0;
            break;
        }

        if (LIKELY(cycles < limit)) continue;

        gb->pending = cycles;
        sync(gb);
        cycles = gb->pending;
        limit = gb->next;
        if (UNLIKELY(s->ei)) {          /* EI works after the next instruction */
            if (++s->ei == 3) { s->ei = 0; s->ime = 1; }
            else limit = 0;
        }
        unsigned wanted = s->io[IO_IF] & s->io[IO_IE] & 31;
        if (wanted && s->ime) {
            unsigned number = (unsigned)__builtin_ctz(wanted);
            s->ime = 0;
            s->io[IO_IF] &= ~(1u << number);
            TICK(); TICK();
            PUSH(pc);
            TICK();
            pc = 0x40 + number * 8;
            limit = gb->next;
        }
        if (UNLIKELY(gb->frame)) break;
    }
done:
    gb->pending = cycles;
    sync(gb);
    s->a = a; s->b = b; s->c = c; s->d = d; s->e = e; s->h = h; s->l = l;
    s->f = FLAGS();
    s->sp = sp;
    s->pc = pc;
}

/* ---- Cartridge ---- */

int gb_open(Gb *gb)
{
    static const uint8_t ram_sizes[6] = { 0, 1, 1, 4, 16, 8 };
    const uint8_t *rom = gb->rom(gb, 0);
    unsigned type = rom[0x147], ram = 0;

    gb->color = rom[0x143] >> 7;
    gb->has_rtc = type == 0x0F || type == 0x10;
    if (type == 0 || type == 8 || type == 9) gb->mapper = MAPPER_NONE;
    else if (type >= 1 && type <= 3) gb->mapper = MAPPER_MBC1;
    else if (type == 5 || type == 6) gb->mapper = MAPPER_MBC2;
    else if (type >= 0x0F && type <= 0x13) gb->mapper = MAPPER_MBC3;
    else if (type >= 0x19 && type <= 0x1E) gb->mapper = MAPPER_MBC5;
    else return -1;
    if (gb->mapper == MAPPER_MBC2) ram = 1;
    else if (rom[0x149] < 6) ram = ram_sizes[rom[0x149]];
    if (gb->multicart) ram = 8;         /* 32 KB for each game */
    gb->ram_banks = ram;
    return 0;
}

void gb_restore(Gb *gb)
{
    memset(gb->rmap, 0, sizeof gb->rmap);
    memset(gb->wmap, 0, sizeof gb->wmap);
    map_rom(gb);
    map_ram(gb);
    map_internal(gb);
    gb_recolor(gb);
    gb->pending = gb->next = 0;
}

void gb_reset(Gb *gb)
{
    GbState *s = &gb->s;
    uint8_t rtc[5];
    memcpy(rtc, s->rtc, sizeof rtc);    /* it has a battery */
    memset(s, 0, sizeof *s);
    memcpy(s->rtc, rtc, sizeof rtc);

    /* As the boot ROM leaves them. */
    s->a = gb->color ? 0x11 : 0x01;
    s->f = gb->color ? 0x80 : 0xB0;
    s->c = gb->color ? 0x00 : 0x13;
    s->d = gb->color ? 0xFF : 0x00;
    s->e = gb->color ? 0x56 : 0xD8;
    s->h = gb->color ? 0x00 : 0x01;
    s->l = gb->color ? 0x0D : 0x4D;
    s->sp = 0xFFFE;
    s->pc = 0x0100;
    s->div = 0xABCC;
    s->mode = 1;
    s->ly = 153;
    s->dot = 400;
    s->rom_bank = s->wram_bank = 1;
    s->rtc_latch = 0xFF;
    s->multi_mask = 0xFF;
    s->io[IO_JOYP] = 0x30;
    s->io[IO_IF] = INT_VBLANK;
    s->io[IO_NR52] = 0x80;
    s->io[IO_LCDC] = 0x91;
    s->io[IO_BGP] = 0xFC;
    s->io[IO_OBP0] = s->io[IO_OBP1] = 0xFF;
    s->io[IO_HDMA5] = 0xFF;
    memset(s->palettes, 0xFF, sizeof s->palettes);
    gb_restore(gb);
}

void gb_title(Gb *gb, char out[17])
{
    const uint8_t *rom = gb->rom(gb, rom_page(gb, 0));
    unsigned n = 0;
    for (; n < (rom[0x143] & 0x80 ? 15 : 16) && rom[0x134 + n] >= ' ' && rom[0x134 + n] < 127; n++)
        out[n] = (char)rom[0x134 + n];
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}
