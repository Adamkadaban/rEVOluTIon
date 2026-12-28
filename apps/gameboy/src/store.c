/* ROMs, saved games and settings in the archive.
 *
 * Files of a game start with its id: A, B and so on are the ROM (mkrom.py), S and T
 * its battery-backed memory, Y the state at exit, and Z the saved state. A saved
 * game goes to the older one of S and T before the other is deleted, so there is
 * always a good one. */
#include <stdlib.h>
#include <string.h>

#include "app.h"

#define BANKS_PER_FILE 42               /* mkrom.py */
#define MEMORY_VERSION 1                /* a new GB_STATE_VERSION must not lose saved games */
#define SPARE_SPACE 0x20000u            /* kept free for the save on exit */

typedef struct {
    char magic[4];                      /* "EGBS": memory, "EGBZ": state */
    uint32_t number, zero[2];
    uint32_t size, crc;                 /* of the data before it was packed */
    uint8_t rtc[5], version;
    uint16_t minute;                    /* of the day; FFFF: not known */
} SaveHeader;
LISTABLE(SaveHeader);

Settings settings;

static const Rom *rom;
static const uint8_t *parts[26];
static uint8_t *work;
static uint32_t work_size, save_number, saved_crc, ram_size;
static uint32_t dirty, quiet, last_save;
static char save_slot = 'T';

static const char *file_name(char slot)
{
    static char name[9];
    unsigned n = strlen(rom->id);
    memcpy(name, rom->id, n);
    name[n] = slot;
    name[n + 1] = 0;
    return name;
}

/* ---- ROMs ---- */

int rom_list(const Rom **list)
{
    u32 cursor = 0, size;
    char name[9];
    int count = 0;
    const Rom *r;
    while (count < ROM_MAX && (r = api->file_next(&cursor, name, &size)) != 0) {
        if (size < sizeof *r || memcmp(r->magic, "EGB1", 4)) continue;
        int i = count++;
        for (; i && strcmp(list[i - 1]->title, r->title) > 0; i--) list[i] = list[i - 1];
        list[i] = r;
    }
    return count;
}

int rom_open(const Rom *r)
{
    rom = r;
    unsigned header = (sizeof *r + r->banks * 2 + 3) & ~3u;
    unsigned files = (r->stored + BANKS_PER_FILE - 1u) / BANKS_PER_FILE;
    for (unsigned i = 0; i < files; i++) {
        u32 size;
        uint32_t first = i ? ROM_PART_HEADER : header, count = r->stored - i * BANKS_PER_FILE;
        const uint8_t *data = api->file_find(file_name('A' + i), &size);
        if (count > BANKS_PER_FILE) count = BANKS_PER_FILE;
        if (!data || size < first + count * GB_BANK || memcmp(data + 4, &r->crc, 4)) return -1;
        parts[i] = data + first;
    }
    gb.rom_banks = r->banks;
    gb.multicart = r->multicart;
    return 0;
}

const uint8_t *rom_bank(Gb *g, unsigned bank)
{
    (void)g;
    unsigned at = rom->bank[bank];
    return parts[at / BANKS_PER_FILE] + at % BANKS_PER_FILE * GB_BANK;
}

/* ---- Packing ---- */

static uint32_t crc32(uint32_t crc, const uint8_t *p, uint32_t size)
{
    static const uint32_t table[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    crc = ~crc;
    while (size--) {
        crc ^= *p++;
        crc = crc >> 4 ^ table[crc & 15];
        crc = crc >> 4 ^ table[crc & 15];
    }
    return ~crc;
}

/* Run-length encoding. A byte n below 128: n + 1 plain bytes follow. Otherwise the next
 * byte is repeated n - 125 times. */
static uint8_t *pack(uint8_t *to, const uint8_t *from, uint32_t size)
{
    const uint8_t *end = from + size, *plain = from;
    while (plain < end) {
        const uint8_t *p = plain;
        unsigned run = 0;
        for (; p < end; p += run) {
            for (run = 1; run < 130 && p + run < end && p[run] == *p; run++) { }
            if (run >= 3) break;
        }
        while (plain < p) {
            unsigned n = p - plain > 128 ? 128 : p - plain;
            *to++ = n - 1;
            memcpy(to, plain, n);
            to += n;
            plain += n;
        }
        if (p < end) {
            *to++ = run + 125;
            *to++ = *p;
            plain = p + run;
        }
    }
    return to;
}

static const uint8_t *unpack(uint8_t *to, uint32_t size, const uint8_t *from, const uint8_t *end)
{
    while (size) {
        if (end - from < 2) return 0;
        unsigned n = *from++;
        if (n < 128) {
            if (++n > size || n > (uint32_t)(end - from)) return 0;
            memcpy(to, from, n);
            from += n;
        } else {
            if ((n -= 125) > size) return 0;
            memset(to, *from++, n);
        }
        to += n;
        size -= n;
    }
    return from;
}

static uint32_t packed_max(uint32_t size) { return size + size / 128 + 2; }

/* ---- Saved games ---- */

int store_init(void)
{
    ram_size = gb.ram_banks * GB_RAM_BANK;
    work_size = sizeof(SaveHeader) + packed_max(sizeof gb.s) + packed_max(ram_size);
    gb.ram = ram_size ? calloc(1, ram_size) : 0;
    work = malloc(work_size);
    return work && (gb.ram || !ram_size) ? 0 : -1;
}

static uint16_t minute_of_day(void)
{
    u32 hour = 99, minute = 99;
    api->get_time(&hour, &minute);
    return hour < 24 && minute < 60 ? hour * 60 + minute : 0xFFFF;
}

static void run_clock(const SaveHeader *h)
{
    uint16_t now = minute_of_day();
    memcpy(gb.s.rtc, h->rtc, sizeof h->rtc);
    if (gb.has_rtc && now != 0xFFFF && h->minute != 0xFFFF)     /* the date is not known */
        gb_rtc_add(&gb, (now + 1440u - h->minute) % 1440 * 60);
}

static int save_version(const char *magic)
{
    return magic[3] == 'S' ? MEMORY_VERSION : GB_STATE_VERSION;
}

static const SaveHeader *find_save(char slot, const char *magic, u32 *size)
{
    const SaveHeader *h = api->file_find(file_name(slot), size);
    return h && *size > sizeof *h && !memcmp(h->magic, magic, 4) &&
           h->version == save_version(magic) ? h : 0;
}

static int write_save(char slot, const char *magic, uint32_t number, uint32_t crc, uint8_t *end)
{
    SaveHeader *h = (SaveHeader *)work;
    memcpy(h->magic, magic, 4);
    h->number = number;
    h->zero[0] = h->zero[1] = 0;
    h->crc = crc;
    h->size = ram_size;
    memcpy(h->rtc, gb.s.rtc, sizeof h->rtc);
    h->version = save_version(magic);
    h->minute = minute_of_day();
    int result = api->file_write(file_name(slot), work, (end - work + 3) & ~3u);
    return result == 0 ? SAVE_OK : result == -2 ? SAVE_FULL : SAVE_ERROR;
}

void battery_load(void)
{
    if (!ram_size) return;
    for (int tries = 0; tries < 2; tries++) {
        u32 size[2];
        const SaveHeader *s = find_save('S', "EGBS", &size[0]), *t = find_save('T', "EGBS", &size[1]);
        int use_t = t && (!s || (int32_t)(t->number - s->number) > 0);
        if (tries) use_t = !use_t;
        const SaveHeader *h = use_t ? t : s;
        if (!h) continue;
        const uint8_t *data = (const uint8_t *)(h + 1);
        if (h->size == ram_size &&
            unpack(gb.ram, ram_size, data, (const uint8_t *)h + size[use_t]) &&
            crc32(0, gb.ram, ram_size) == h->crc) {
            save_slot = use_t ? 'T' : 'S';
            save_number = h->number;
            saved_crc = h->crc;
            run_clock(h);
            return;
        }
    }
    memset(gb.ram, 0, ram_size);
    saved_crc = crc32(0, gb.ram, ram_size);
}

int battery_save(void)
{
    if (!ram_size) return SAVE_OK;
    uint32_t crc = crc32(0, gb.ram, ram_size);
    gb.ram_written = dirty = quiet = 0;
    last_save = api->ticks();
    if (crc == saved_crc && !gb.has_rtc) return SAVE_OK;
    char other = save_slot == 'S' ? 'T' : 'S';
    int result = write_save(other, "EGBS", save_number + 1, crc,
                            pack(work + sizeof(SaveHeader), gb.ram, ram_size));
    if (result == SAVE_OK) {
        api->file_delete(file_name(save_slot));
        save_slot = other;
        save_number++;
        saved_crc = crc;
    }
    return result;
}

/* Decides when to store the save RAM. Games with 32 KB, such as Pokemon, use the first
 * 8 KB as working memory and the rest only for saves, so changes there are stored at
 * once. Smaller ones may use all of it as working memory: at most every 30 seconds. */
void battery_note(void)
{
    if (!ram_size) return;
    if (!gb.ram_written) {
        quiet++;
    } else {
        dirty |= gb.ram_written;
        gb.ram_written = quiet = 0;
    }
    uint32_t saved_games = gb.multicart ? 0xEE : gb.ram_banks >= 4 ? 0xFFFE : 1;
    if (!(dirty & saved_games) || quiet < 45) return;
    if (gb.ram_banks < 4 && api->ticks() - last_save < 30000) return;
    uint32_t before = saved_crc;
    if (api->file_space() < SPARE_SPACE + ram_size) {
        dirty = 0;
        notify("Not saved: archive almost full", 1);
        return;
    }
    int result = battery_save();
    if (result != SAVE_OK) notify(result == SAVE_FULL ? "Save failed: archive full" : "Save failed", 1);
    else if (saved_crc != before) notify("Saved", 0);
}

/* ---- States ---- */

int state_exists(char slot)
{
    u32 size;
    return find_save(slot, "EGBZ", &size) != 0;
}

int state_save(char slot)
{
    uint8_t *end = pack(work + sizeof(SaveHeader), (uint8_t *)&gb.s, sizeof gb.s);
    end = pack(end, gb.ram, ram_size);
    uint32_t crc = crc32(crc32(0, (uint8_t *)&gb.s, sizeof gb.s), gb.ram, ram_size);
    return write_save(slot, "EGBZ", save_number, crc, end);
}

int state_load(char slot)
{
    u32 size;
    const SaveHeader *h = find_save(slot, "EGBZ", &size);
    if (!h || h->size != ram_size) return -1;
    const uint8_t *data = (const uint8_t *)(h + 1), *end = (const uint8_t *)h + size, *ram_data;
    /* Check it before anything is replaced. */
    uint32_t crc;
    if (!(ram_data = unpack(work, sizeof gb.s, data, end))) return -1;
    crc = crc32(0, work, sizeof gb.s);
    if (ram_size && !unpack(work, ram_size, ram_data, end)) return -1;
    if (crc32(crc, work, ram_size) != h->crc) return -1;
    unpack((uint8_t *)&gb.s, sizeof gb.s, data, end);
    unpack(gb.ram, ram_size, ram_data, end);
    run_clock(h);
    gb_restore(&gb);
    gb.ram_written = ~0u >> 1;
    return 0;
}

/* A state has the save RAM, too. After a crash, the one from the exit before is older
 * than what the game saved since, and must not replace it. */
int place_load(void)
{
    u32 size;
    const SaveHeader *h = find_save('Y', "EGBZ", &size);
    if (!h || (int32_t)(h->number - save_number) < 0) return -1;
    return state_load('Y');
}

/* ---- Settings ---- */

static Settings stored;

void settings_load(void)
{
    u32 size;
    const Settings *s = api->file_find("GBSET", &size);
    if (s && size >= sizeof *s && !memcmp(s->magic, "EGBC", 4) && s->version == 1 && s->screen < SCREEN_MODES) settings = *s;
    memcpy(settings.magic, "EGBC", 4);
    settings.version = 1;
    stored = settings;
}

void settings_save(void)
{
    if (memcmp(&stored, &settings, sizeof stored) &&
        !api->file_write("GBSET", &settings, sizeof settings)) stored = settings;
}
