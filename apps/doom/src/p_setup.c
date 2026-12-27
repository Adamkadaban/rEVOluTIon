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
//	Do all the WAD I/O, get map description,
//	set up initial state and misc. LUTs.
//



#include <math.h>

#include "z_zone.h"

#include "port.h"
#include "m_bbox.h"

#include "g_game.h"

#include "w_wad.h"

#include "doomdef.h"
#include "p_local.h"

#include "s_sound.h"

#include "doomstat.h"


void	P_SpawnMapThing (mapthing_t*	mthing);


//
// MAP related Lookup tables.
// Evo port: everything that does not change during play is read from the
// archive in place. RAM holds sectors, texture numbers and line flags.
//
int		numvertexes;
const vertex_t*	vertexes;

int		numsegs;
const seg_t*	segs;

int		numsectors;
sector_t*	sectors;

int		numsubsectors;
const subsector_t* subsectors;

int		numnodes;
const node_t*	nodes;

int		numlines;
line_t*		lines;
const maplinedef_t* linedefs;

int		numsides;
side_t*		sides;
const mapside_t* mapsides;

// BLOCKMAP
int		bmapwidth;
int		bmapheight;	// size in mapblocks
const short*	blockmap;
// offsets in blockmap are from here
const short*	blockmaplump;
// origin of block map
fixed_t		bmaporgx;
fixed_t		bmaporgy;
// for thing chains
mobj_t**	blocklinks;

// REJECT
const byte*	rejectmatrix;


// Maintain single and multi player starting spots.
#define MAX_DEATHMATCH_STARTS	10

mapthing_t	deathmatchstarts[MAX_DEATHMATCH_STARTS];
mapthing_t*	deathmatch_p;
mapthing_t	playerstarts[MAXPLAYERS];





// validcount marks are 16 bits. Clear old ones before the counter wraps.
void P_NextValidCount (void)
{
    if (++validcount < 0x10000)
	return;
    for (int i = 0; i < numlines; i++)
	lines[i].validcount = 0;
    for (int i = 0; i < numsectors; i++)
	sectors[i].validcount = 0;
    validcount = 1;
}

sector_t *SegBack (const seg_t *seg)
{
    static sector_t null_sector;
    const maplinedef_t *def = &linedefs[SEGLINE (seg)];
    int side;

    if (!(lines[SEGLINE (seg)].flags & ML_TWOSIDED))
	return NULL;
    side = def->sidenum[SEGSIDE (seg) ^ 1];
    // A two sided line without a second side: vanilla reads address zero.
    return side < 0 || side >= numsides ? &null_sector : SideSector (side);
}

static const void *LoadLump (int lump, int *count, int size)
{
    *count = W_LumpLength (lump) / size;
    return W_LumpData (lump);
}

// mkwad.py packs data that is only needed here, such as line flags, by column:
// all low bytes, then all high bytes. Unpack it into rows of "columns" 16-bit
// values. Returns the rows, to be freed by the caller.
static short *LoadColumns (const void *data, int rows, int columns)
{
    int count = rows * columns;
    byte *raw = Z_Malloc (count * 2, PU_STATIC, 0);
    short *out = Z_Malloc (count * 2, PU_STATIC, 0);

    W_Unpack (data, raw, count * 2);
    for (int c = 0, i = 0; c < columns; c++)
	for (int r = 0; r < rows; r++, i++)
	    out[r * columns + c] = raw[i] | raw[count + i] << 8;
    Z_Free (raw);
    return out;
}

// Floor and ceiling names have been replaced by numbers.
static void P_LoadSectors (int lump)
{
    const int *data = W_LumpData (lump);
    short *rows, *row;
    sector_t *ss;

    numsectors = *data;
    row = rows = LoadColumns (data + 1, numsectors, 7);
    sectors = ss = Z_Malloc (numsectors * sizeof (*ss), PU_LEVEL, 0);
    memset (sectors, 0, numsectors * sizeof (*ss));
    for (int i = 0; i < numsectors; i++, ss++, row += 7)
    {
	ss->floorheight = FX (row[0]);
	ss->ceilingheight = FX (row[1]);
	ss->floorpic = row[2];
	ss->ceilingpic = row[3];
	ss->lightlevel = row[4];
	ss->special = row[5];
	ss->tag = row[6];
    }
    Z_Free (rows);
}

// u32 count, constant parts, then the packed texture offsets and numbers.
static void P_LoadSideDefs (int lump)
{
    const int *data = W_LumpData (lump);
    short *rows, *row;

    numsides = *data;
    mapsides = (const mapside_t *) (data + 1);
    row = rows = LoadColumns (mapsides + numsides, numsides, 4);
    sides = Z_Malloc (numsides * sizeof (*sides), PU_LEVEL, 0);
    for (int i = 0; i < numsides; i++, row += 4)
    {
	sides[i].textureoffset = row[0];
	sides[i].toptexture = row[1];
	sides[i].bottomtexture = row[2];
	sides[i].midtexture = row[3];
    }
    Z_Free (rows);
}

// u32 count, constant parts, then the packed flags, specials and tags.
static void P_LoadLineDefs (int lump)
{
    const int *data = W_LumpData (lump);
    short *rows, *row;

    numlines = *data;
    linedefs = (const maplinedef_t *) (data + 1);
    row = rows = LoadColumns (linedefs + numlines, numlines, 3);
    lines = Z_Malloc (numlines * sizeof (*lines), PU_LEVEL, 0);
    for (int i = 0; i < numlines; i++, row += 3)
    {
	lines[i].flags = row[0];
	lines[i].special = row[1];
	lines[i].tag = row[2];
	lines[i].validcount = 0;
    }
    Z_Free (rows);
}

static void P_LoadBlockMap (int lump)
{
    int size;

    blockmaplump = W_LumpData (lump);
    blockmap = blockmaplump + 4;
    bmaporgx = FX (blockmaplump[0]);
    bmaporgy = FX (blockmaplump[1]);
    bmapwidth = blockmaplump[2];
    bmapheight = blockmaplump[3];
    size = sizeof (*blocklinks) * bmapwidth * bmapheight;
    blocklinks = Z_Malloc (size, PU_LEVEL, 0);
    memset (blocklinks, 0, size);
}

static void P_LoadReject (int lump)
{
    int size = (numsectors * numsectors + 7) / 8;

    rejectmatrix = W_LumpData (lump);
    if (W_LumpLength (lump) < size)
    {
	byte *copy = Z_Malloc (size, PU_LEVEL, 0);
	memset (copy, 0, size);
	memcpy (copy, rejectmatrix, W_LumpLength (lump));
	rejectmatrix = copy;
    }
}

static void P_LoadThings (int lump)
{
    const byte *data = W_LumpData (lump);
    int size = *(const int *) data;
    mapthing_t *things = Z_Malloc (size, PU_STATIC, 0), *mt = things;

    W_Unpack (data, things, size);
    for (int i = size / sizeof (*mt); i; i--, mt++)
    {
	// Do not spawn cool, new monsters if !commercial
	if (gamemode != commercial)
	{
	    static const byte doom2only[] = { 68, 64, 88, 89, 69, 67, 71, 65, 66, 84 };
	    // Vanilla stops at the first one.
	    if (memchr (doom2only, mt->type, sizeof (doom2only)) && mt->type < 256)
		break;
	}
	P_SpawnMapThing (mt);
    }
    Z_Free (things);
}

//
// P_GroupLines
// Builds sector line lists.
// Finds block bounding boxes for sectors.
//
static void P_GroupLines (void)
{
    unsigned short *linebuffer;
    int total = 0;
    line_t *li = lines;
    sector_t *sector = sectors;

    for (int i = 0; i < numlines; i++, li++)
    {
	sector_t *front = LineFront (li), *back = LineBack (li);
	total++;
	front->linecount++;
	if (back && back != front)
	{
	    back->linecount++;
	    total++;
	}
    }

    linebuffer = Z_Malloc (total * sizeof (*linebuffer), PU_LEVEL, 0);
    for (int i = 0; i < numsectors; i++)
    {
	sectors[i].lines = linebuffer;
	linebuffer += sectors[i].linecount;
	sectors[i].linecount = 0;
    }

    li = lines;
    for (int i = 0; i < numlines; i++, li++)
    {
	sector_t *front = LineFront (li), *back = LineBack (li);
	front->lines[front->linecount++] = i;
	if (back && back != front)
	    back->lines[back->linecount++] = i;
    }

    for (int i = 0; i < numsectors; i++, sector++)
    {
	fixed_t bbox[4];
	int block;

	M_ClearBox (bbox);
	for (int j = 0; j < sector->linecount; j++)
	{
	    li = SECLINE (sector, j);
	    M_AddToBox (bbox, LineV1X (li), LineV1Y (li));
	    M_AddToBox (bbox, LineV2X (li), LineV2Y (li));
	}

	// adjust bounding box to map blocks
	block = (bbox[BOXTOP]-bmaporgy+MAXRADIUS)>>MAPBLOCKSHIFT;
	sector->blockbox[BOXTOP] = block >= bmapheight ? bmapheight-1 : block;
	block = (bbox[BOXBOTTOM]-bmaporgy-MAXRADIUS)>>MAPBLOCKSHIFT;
	sector->blockbox[BOXBOTTOM] = block < 0 ? 0 : block;
	block = (bbox[BOXRIGHT]-bmaporgx+MAXRADIUS)>>MAPBLOCKSHIFT;
	sector->blockbox[BOXRIGHT] = block >= bmapwidth ? bmapwidth-1 : block;
	block = (bbox[BOXLEFT]-bmaporgx-MAXRADIUS)>>MAPBLOCKSHIFT;
	sector->blockbox[BOXLEFT] = block < 0 ? 0 : block;
    }
}


//
// P_SetupLevel
//
void
P_SetupLevel
( int		episode,
  int		map,
  int		playermask,
  skill_t	skill)
{
    int		i;
    char	lumpname[9];
    int		lumpnum;
	
    totalkills = totalitems = totalsecret = wminfo.maxfrags = 0;
    wminfo.partime = 180;
    for (i=0 ; i<MAXPLAYERS ; i++)
    {
	players[i].killcount = players[i].secretcount 
	    = players[i].itemcount = 0;
    }

    // Initial height of PointOfView
    // will be set by player think.
    players[consoleplayer].viewz = 1; 

    // Make sure all sounds are stopped before Z_FreeTags.
    S_Start ();			

    Z_FreeTags (PU_LEVEL, PU_PURGELEVEL-1);

    // UNUSED W_Profile ();
    P_InitThinkers ();
	   
    // find map name
    if ( gamemode == commercial)
    {
	if (map<10)
	    DEH_snprintf(lumpname, 9, "map0%i", map);
	else
	    DEH_snprintf(lumpname, 9, "map%i", map);
    }
    else
    {
	lumpname[0] = 'E';
	lumpname[1] = '0' + episode;
	lumpname[2] = 'M';
	lumpname[3] = '0' + map;
	lumpname[4] = 0;
    }

    lumpnum = W_GetNumForName (lumpname);
	
    leveltime = 0;
	
    // note: most of this ordering is important	
    P_LoadBlockMap (lumpnum+ML_BLOCKMAP);
    vertexes = LoadLump (lumpnum+ML_VERTEXES, &numvertexes, sizeof (*vertexes));
    P_LoadSectors (lumpnum+ML_SECTORS);
    P_LoadSideDefs (lumpnum+ML_SIDEDEFS);

    P_LoadLineDefs (lumpnum+ML_LINEDEFS);
    subsectors = LoadLump (lumpnum+ML_SSECTORS, &numsubsectors, sizeof (*subsectors));
    nodes = LoadLump (lumpnum+ML_NODES, &numnodes, sizeof (*nodes));
    segs = LoadLump (lumpnum+ML_SEGS, &numsegs, sizeof (*segs));

    P_GroupLines ();
    P_LoadReject (lumpnum+ML_REJECT);

    bodyqueslot = 0;
    deathmatch_p = deathmatchstarts;
    P_LoadThings (lumpnum+ML_THINGS);
    
    // if deathmatch, randomly spawn the active players
    if (deathmatch)
    {
	for (i=0 ; i<MAXPLAYERS ; i++)
	    if (playeringame[i])
	    {
		players[i].mo = NULL;
		G_DeathMatchSpawnPlayer (i);
	    }
			
    }

    // clear special respawning que
    iquehead = iquetail = 0;		
	
    // set up world state
    P_SpawnSpecials ();
	
    // build subsector connect matrix
    //	UNUSED P_ConnectSubsectors ();

    //printf ("free memory: 0x%x\n", Z_FreeMemory());

}



//
// P_Init
//
void P_Init (void)
{
    P_InitSwitchList ();
    P_InitPicAnims ();
    R_InitSprites (sprnames);
}



