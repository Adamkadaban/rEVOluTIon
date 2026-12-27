//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//	Wall textures, flats and sprites.
//
// Evo port: texture definitions are read in place from the TEXINFO lump.
// Vanilla keeps whole composite textures and a table for every column in RAM.
// Here a column covered by one patch is used in place, as in vanilla, and a
// column with several patches is put together when it is needed, in a small
// cache. That costs about as much as drawing the column once.
//
#pragma GCC optimize ("O2")            // hot; the rest is built for size
#include "port.h"
#include "z_zone.h"
#include "w_wad.h"
#include "doomdef.h"
#include "r_local.h"
#include "p_local.h"
#include "doomstat.h"
#include "r_data.h"

int firstflat, lastflat, numflats;
int firstspritelump, lastspritelump, numspritelumps;
int numtextures;

// for global animation
unsigned short *flattranslation;
unsigned short *texturetranslation;

static const unsigned int *texoffsets;

// In RAM, because the inner loops read it for every pixel.
lighttable_t colormaps[NUMCOLORMAPS_ALL * 256];

#define CACHE_COLUMNS 128               // power of two
#define COLUMN_HEIGHT 128               // R_DrawColumn wraps at 128 rows

static struct
{
    unsigned int tag;                   // texture << 16 | column, plus one
    byte post[3];                       // a post header, for masked textures
    byte pixels[COLUMN_HEIGHT];
    byte end[2];
} colcache[CACHE_COLUMNS];

const texinfo_t *R_TexInfo (int tex)
{
    return (const texinfo_t *) ((const byte *) texoffsets + texoffsets[tex + 1]);
}

static const column_t *PatchColumn (const texinfo_patch_t *p, int col)
{
    const patch_t *patch = W_LumpData (p->lump);
    return PATCHCOLUMN (patch, col - p->x);
}

static byte *CompositeColumn (const texinfo_t *info, int tex, int col)
{
    unsigned int tag = ((unsigned int) tex << 16 | col) + 1;
    unsigned int slot = (col + tex * 37u) & (CACHE_COLUMNS - 1);
    byte *pixels = colcache[slot].pixels;
    int height = info->height < COLUMN_HEIGHT ? info->height : COLUMN_HEIGHT;

    if (colcache[slot].tag == tag)
	return pixels;
    colcache[slot].tag = tag;
    colcache[slot].post[0] = 0;
    colcache[slot].post[1] = height;
    pixels[height + 1] = 0xff;
    memset (pixels, 0, height);

    // The patches are drawn back to front.
    for (int i = 0; i < info->patchcount; i++)
    {
	const texinfo_patch_t *p = &info->patches[i];

	if (col < p->x || col >= p->x + p->width)
	    continue;
	for (const column_t *post = PatchColumn (p, col); post->topdelta != 0xff;
	     post = (const column_t *) ((const byte *) post + post->length + 4))
	{
	    const byte *source = (const byte *) post + 3;
	    int position = p->y + post->topdelta;
	    int count = post->length;

	    // Vanilla does not skip the source pixels here either.
	    if (position < 0)
	    {
		count += position;
		position = 0;
	    }
	    if (position + count > height)
		count = height - position;
	    if (count > 0)
		memcpy (pixels + position, source, count);
	}
    }
    return pixels;
}

const byte *R_GetColumn (int tex, int col)
{
    const texinfo_t *info = R_TexInfo (tex);
    const texinfo_patch_t *only = NULL;

    col &= info->widthmask;
    for (int i = 0; i < info->patchcount; i++)
    {
	const texinfo_patch_t *p = &info->patches[i];
	if (col >= p->x && col < p->x + p->width)
	{
	    if (only)
		return CompositeColumn (info, tex, col);
	    only = p;
	}
    }
    if (!only)
	return CompositeColumn (info, tex, col);
    return (const byte *) PatchColumn (only, col) + 3;
}

void R_InitData (void)
{
    texoffsets = W_CacheLumpName ("TEXINFO", PU_STATIC);
    numtextures = texoffsets[0];
    texturetranslation = Z_Malloc ((numtextures + 1) * sizeof (*texturetranslation), PU_STATIC, 0);
    for (int i = 0; i < numtextures; i++)
	texturetranslation[i] = i;

    firstflat = W_GetNumForName ("F_START") + 1;
    lastflat = W_GetNumForName ("F_END") - 1;
    numflats = lastflat - firstflat + 1;
    flattranslation = Z_Malloc ((numflats + 1) * sizeof (*flattranslation), PU_STATIC, 0);
    for (int i = 0; i < numflats; i++)
	flattranslation[i] = i;

    firstspritelump = W_GetNumForName ("S_START") + 1;
    lastspritelump = W_GetNumForName ("S_END") - 1;
    numspritelumps = lastspritelump - firstspritelump + 1;

    memcpy (colormaps, W_CacheLumpName ("COLORMAP", PU_STATIC), sizeof (colormaps));
}

int R_FlatNumForName (const char *name)
{
    int i = W_CheckNumForName (name);

    if (i == -1)
	I_Error ("R_FlatNumForName: %.8s not found", name);
    return i - firstflat;
}

int R_CheckTextureNumForName (const char *name)
{
    // "NoTexture" marker.
    if (name[0] == '-')
	return 0;
    for (int i = 0; i < numtextures; i++)
	if (!strncasecmp (R_TexInfo (i)->name, name, 8))
	    return i;
    return -1;
}

int R_TextureNumForName (const char *name)
{
    int i = R_CheckTextureNumForName (name);

    if (i == -1)
	I_Error ("R_TextureNumForName: %.8s not found", name);
    return i;
}
