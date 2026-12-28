/* Saves of the bundled games: files, which a computer can copy. Older versions used
 * the save slots. Such a save moves to a file when the game starts. */
#ifndef APPS_SAVE_H
#define APPS_SAVE_H

#include "evo_api.h"

/* Saves start with their tag. Returns 0, or below 0 if it was not saved. */
static int store_save(AppAPI *api, const char *file, int slot, u32 tag, const void *data, u32 size) {
    u32 old = 0;
    int full = api->file_write(file, data, size);
    if (full) {                         /* the slot still has room */
        full = api->save_write(slot, data, size);
        if (!full) api->file_delete(file);
    } else if (api->save_size(slot) == size && api->save_read(slot, &old, sizeof old) == (int)size && old == tag) {
        api->save_write(slot, 0, 0);
    }
    return full;
}

/* Returns 1 if there is one with this tag and size. */
static int load_save(AppAPI *api, const char *file, int slot, u32 tag, void *out, u32 size) {
    u32 stored, old = 0;
    const u8 *data = api->file_find(file, &stored);
    if (data) {
        if (stored != size || *(const u32 *)data != tag) return 0;
        /* volatile: the compiler would call memcpy, which these apps do not have */
        for (volatile u8 *to = out; to < (u8 *)out + size;) *to++ = *data++;
        return 1;
    }
    if (api->save_size(slot) != size || api->save_read(slot, &old, sizeof old) != (int)size ||
        old != tag || api->save_read(slot, out, size) != (int)size) return 0;
    store_save(api, file, slot, tag, out, size);
    return 1;
}

#endif
