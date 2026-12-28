/* Tests store.c on a computer, with an archive made of memory. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"

static struct { char name[9]; u8 *data; u32 size; } files[32];
static u32 room = 1000000, now = 100000;
static int failures;
static char note[80];

#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static int at(const char *name)
{
    for (int i = 0; i < 32; i++) if (files[i].data && !strcmp(files[i].name, name)) return i;
    return -1;
}
static const void *file_find(const char *name, u32 *size)
{
    int i = at(name);
    *size = i < 0 ? 0 : files[i].size;
    return i < 0 ? 0 : files[i].data;
}
static int file_delete(const char *name)
{
    int i = at(name);
    if (i < 0) return -1;
    free(files[i].data);
    files[i].data = 0;
    return 0;
}
static int file_write(const char *name, const void *data, u32 size)
{
    if (size > room) return -2;
    CHECK(size < 16 || !memcmp((const u8 *)data + 8, "\0\0\0\0\0\0\0", 8));    /* LISTABLE */
    file_delete(name);
    for (int i = 0; i < 32; i++) if (!files[i].data) {
        strcpy(files[i].name, name);
        files[i].data = malloc(size);
        memcpy(files[i].data, data, files[i].size = size);
        return 0;
    }
    return -1;
}
static u32 file_space(void) { return room; }
static u32 ticks(void) { return now; }
static void get_time(u32 *hour, u32 *minute) { *hour = 23; *minute = 59; }
void notify(const char *text, int failed) { (void)failed; snprintf(note, sizeof note, "%s", text); }

static AppAPI table;
AppAPI *api = &table;
Gb gb;

static const u8 *no_rom(Gb *g, unsigned bank)
{
    static u8 data[GB_BANK];
    (void)g; (void)bank;
    return data;
}

/* As when the app starts: nothing is left from before but the files. */
static void launch_with(int ram_banks)
{
    static const char id[8] = "GBTEST";
    static Rom rom;
    memcpy(rom.id, id, sizeof id);
    memset(&gb, 0, sizeof gb);
    CHECK(rom_open(&rom) == 0);
    gb.mapper = MAPPER_MBC3;
    gb.rom_banks = 2;
    gb.ram_banks = ram_banks;
    gb.rom = no_rom;
    CHECK(store_init() == 0);
    battery_load();
}

static void launch(void) { launch_with(4); }

static void game_saves(u8 value)
{
    memset(gb.ram + GB_RAM_BANK, value, 100);
    gb.ram_written = 2;
    note[0] = 0;
    for (int i = 0; i < 60; i++) battery_note();
}

int main(void)
{
    table.file_find = file_find; table.file_write = file_write; table.file_delete = file_delete;
    table.file_space = file_space; table.ticks = ticks; table.get_time = get_time;

    launch();
    CHECK(place_load() == -1);
    game_saves(11);
    CHECK(!strcmp(note, "Saved"));
    CHECK((at("GBTESTS") >= 0) + (at("GBTESTT") >= 0) == 1);

    /* Pictures in the first bank are not worth a write. */
    gb.ram[5] = 1;
    gb.ram_written = 1;
    note[0] = 0;
    for (int i = 0; i < 200; i++) battery_note();
    CHECK(!note[0]);

    /* Quit, and continue. */
    gb.s.pc = 0x1234;
    gb.s.wram[77] = 7;
    CHECK(battery_save() == SAVE_OK && state_save('Y') == SAVE_OK);
    launch();
    CHECK(gb.ram[GB_RAM_BANK] == 11 && gb.ram[5] == 1);
    CHECK(place_load() == 0 && gb.s.pc == 0x1234 && gb.s.wram[77] == 7);

    /* The game saves, then the calculator crashes: the old place must not win. */
    game_saves(22);
    launch();
    CHECK(gb.ram[GB_RAM_BANK] == 22);
    CHECK(place_load() == -1);
    CHECK(gb.ram[GB_RAM_BANK] == 22);

    /* The power goes off between writing the new copy and deleting the old one. */
    int old = at("GBTESTS") >= 0 ? at("GBTESTS") : at("GBTESTT");
    char name[9], other[9];
    strcpy(name, files[old].name);
    u32 size = files[old].size;
    u8 *copy = malloc(size);
    memcpy(copy, files[old].data, size);
    game_saves(33);
    CHECK(at(name) < 0);
    CHECK(file_write(name, copy, size) == 0);
    launch();
    CHECK(gb.ram[GB_RAM_BANK] == 33);

    /* The newer copy is damaged: the older one is used. */
    strcpy(other, name);
    other[6] = name[6] == 'S' ? 'T' : 'S';
    files[at(other)].data[files[at(other)].size / 2] ^= 0x55;
    launch();
    CHECK(gb.ram[GB_RAM_BANK] == 22);

    /* A full archive: nothing that is stored gets lost, and it is reported. */
    game_saves(44);
    room = 40;
    game_saves(55);
    CHECK(!strncmp(note, "Not saved", 9) || !strncmp(note, "Save failed", 11));
    CHECK(battery_save() == SAVE_FULL || gb.ram[GB_RAM_BANK] != 55);
    CHECK(state_save('Z') == SAVE_FULL);
    launch();
    CHECK(gb.ram[GB_RAM_BANK] == 44);

    /* Memory that does not pack well fits in the buffer, and comes back. */
    room = 1000000;
    srand(1);
    for (u32 i = 0; i < 4 * GB_RAM_BANK; i++) gb.ram[i] = rand() % 3 ? rand() : i ? gb.ram[i - 1] : 0;
    memcpy(gb.s.vram, gb.ram, sizeof gb.s.vram);
    u8 *all = malloc(4 * GB_RAM_BANK);
    memcpy(all, gb.ram, 4 * GB_RAM_BANK);
    CHECK(battery_save() == SAVE_OK && state_save('Z') == SAVE_OK);
    launch();
    CHECK(!memcmp(gb.ram, all, 4 * GB_RAM_BANK));
    memset(gb.ram, 0, 4 * GB_RAM_BANK);
    CHECK(state_load('Z') == 0 && !memcmp(gb.ram, all, 4 * GB_RAM_BANK));
    CHECK(!memcmp(gb.s.vram, all, sizeof gb.s.vram));

    /* A game without memory has nothing to save. Loading a state marks it as written. */
    launch_with(0);
    CHECK(state_save('Z') == SAVE_OK && state_load('Z') == 0);
    room = 40;
    now += 60000;
    note[0] = 0;
    for (int i = 0; i < 60; i++) battery_note();
    CHECK(!note[0]);

    printf(failures ? "%d failed\n" : "ok\n", failures);
    return failures != 0;
}
