//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// DESCRIPTION:
//  Refresh module, data I/O, caching, retrieval of graphics
//  by name.
//
#ifndef __R_DATA__
#define __R_DATA__

#include "r_defs.h"
#include "r_state.h"

// TEXINFO lump made by mkwad.py: u32 count, u32 offsets[count], entries.
typedef struct
{
    short x, y;
    unsigned short lump, width;
} texinfo_patch_t;

typedef struct
{
    char name[8];
    unsigned short width, height, widthmask, patchcount;
    texinfo_patch_t patches[];
} texinfo_t;

const texinfo_t *R_TexInfo (int tex);
#define TEXTUREHEIGHT(tex) FX (R_TexInfo (tex)->height)

// Retrieve column data for span blitting.
const byte *R_GetColumn (int tex, int col);

void R_InitData (void);

// Called by P_Ticker for switches and animations, returns the texture number
// for the texture name.
int R_FlatNumForName (const char *name);
int R_TextureNumForName (const char *name);
int R_CheckTextureNumForName (const char *name);

#endif
