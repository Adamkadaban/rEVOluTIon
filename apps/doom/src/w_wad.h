// Evo port: lumps live in archive files made by mkwad.py and are used in
// place. "Caching" a lump only computes its address.
#ifndef __W_WAD__
#define __W_WAD__

#include "doomtype.h"

typedef struct
{
    char name[8];
    unsigned int location;      // flags << 28 | file << 24 | offset
    unsigned int size;
} lumpinfo_t;

#define LUMP_PAGE 1             // ZX7-compressed 320x200 picture

extern const lumpinfo_t *lumpinfo;
extern unsigned int numlumps;
extern const byte *wadfiles[8];

void W_Init (void);
int W_CheckNumForName (const char *name);
int W_GetNumForName (const char *name);

static inline const void *W_LumpData (int lump)
{
    unsigned int location = lumpinfo[lump].location;
    return wadfiles[location >> 24 & 15] + (location & 0xffffff);
}

#define W_LumpLength(lump) ((int) lumpinfo[lump].size)
#define W_CacheLumpNum(lump, tag) ((void *) W_LumpData (lump))
#define W_CacheLumpName(name, tag) W_CacheLumpNum (W_GetNumForName (name), tag)
#define W_ReleaseLumpNum(lump)
#define W_ReleaseLumpName(name)

// Unpack "u32 size, ZX7 stream". Returns the size.
int W_Unpack (const byte *src, void *dest, int max);

#endif
