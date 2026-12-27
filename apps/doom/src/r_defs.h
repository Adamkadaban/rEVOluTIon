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
//      Refresh/rendering module, shared data struct definitions.
//


#ifndef __R_DEFS__
#define __R_DEFS__


// Screenwidth.
#include "doomdef.h"
#include "doomdata.h"

// Some more or less basic data types
// we depend on.
#include "m_fixed.h"

// We rely on the thinker data struct
// to handle sound origins in sectors.
#include "d_think.h"
// SECTORS do store MObjs anyway.
#include "p_mobj.h"

#include "port.h"

#include "v_patch.h"




// Silhouette, needed for clipping Segs (mainly)
// and sprites representing things.
#define SIL_NONE		0
#define SIL_BOTTOM		1
#define SIL_TOP			2
#define SIL_BOTH		3

#define MAXDRAWSEGS		256





//
// INTERNAL MAP TYPES
//  used by play and refresh
//

//
// Your plain vanilla vertex.
// Note: transformed values not buffered locally,
//  like some DOOM-alikes ("wt", "WebView") did.
//
// Evo port: map data stays in the archive in its WAD form (doomdata.h), and
// RAM holds only what changes during play. The accessors below hide that.
typedef mapvertex_t vertex_t;
typedef mapnode_t node_t;
typedef mapseg_t seg_t;
typedef mapsubsector_t subsector_t;


// Forward of LineDefs, for Sectors.
struct line_s;

//
// The SECTORS record, at runtime.
// Stores things/mobjs.
//
typedef	struct
{
    fixed_t	floorheight;
    fixed_t	ceilingheight;
    short	floorpic;
    short	ceilingpic;
    short	lightlevel;
    short	special;
    short	tag;

    // 0 = untraversed, 1,2 = sndlines -1
    byte	soundtraversed;

    // thing that made a sound (or null)
    mobj_t*	soundtarget;

    // mapblock bounding box for height changes
    short	blockbox[4];

    // if == validcount, already checked
    unsigned short	validcount;

    // list of mobjs in sector
    mobj_t*	thinglist;

    // thinker_t for reversable actions
    void*	specialdata;

    unsigned short	linecount;
    unsigned short*	lines;	// [linecount] indexes
    
} sector_t;




//
// The SideDef.
//
typedef struct
{
    short	textureoffset;          // whole units
    short	toptexture;
    short	bottomtexture;
    short	midtexture;
} side_t;

// Constant part, in the archive.
typedef struct
{
    short	rowoffset;
    unsigned short sector;
} mapside_t;



//
// Move clipping aid for LineDefs.
//
typedef enum
{
    ST_HORIZONTAL,
    ST_VERTICAL,
    ST_POSITIVE,
    ST_NEGATIVE

} slopetype_t;



typedef struct line_s
{
    short	flags;
    short	special;
    short	tag;
    unsigned short validcount;          // if == validcount, already checked
} line_t;

extern const vertex_t *vertexes;
extern const maplinedef_t *linedefs;
extern const mapside_t *mapsides;
extern const seg_t *segs;
extern sector_t *sectors;
extern side_t *sides;
extern line_t *lines;
extern int numsides;

#define SEGLINE(seg)    ((seg)->lineside & 0x7fff)
#define SEGSIDE(seg)    ((seg)->lineside >> 15)

#define LDEF(ld)        (&linedefs[(ld) - lines])
#define SIDENUM(ld, i)  (LDEF (ld)->sidenum[i])

#define FX(v)           ((fixed_t) ((unsigned) (v) << FRACBITS))
#define VX(n)           FX (vertexes[n].x)
#define VY(n)           FX (vertexes[n].y)

static inline fixed_t LineV1X (const line_t *ld) { return VX (LDEF (ld)->v1); }
static inline fixed_t LineV1Y (const line_t *ld) { return VY (LDEF (ld)->v1); }
static inline fixed_t LineV2X (const line_t *ld) { return VX (LDEF (ld)->v2); }
static inline fixed_t LineV2Y (const line_t *ld) { return VY (LDEF (ld)->v2); }
static inline fixed_t LineDX (const line_t *ld)
{ const maplinedef_t *d = LDEF (ld); return VX (d->v2) - VX (d->v1); }
static inline fixed_t LineDY (const line_t *ld)
{ const maplinedef_t *d = LDEF (ld); return VY (d->v2) - VY (d->v1); }

static inline slopetype_t LineSlope (const line_t *ld)
{
    fixed_t dx = LineDX (ld), dy = LineDY (ld);
    if (!dx) return ST_VERTICAL;
    if (!dy) return ST_HORIZONTAL;
    // Vanilla tests FixedDiv (dy, dx) > 0, which rounds towards zero.
    return FixedDiv (dy, dx) > 0 ? ST_POSITIVE : ST_NEGATIVE;
}

static inline sector_t *SideSector (int sidenum)
{ return &sectors[mapsides[sidenum].sector]; }
#define ROWOFFSET(sidenum) FX (mapsides[sidenum].rowoffset)

static inline sector_t *LineFront (const line_t *ld)
{ int n = SIDENUM (ld, 0); return n == -1 ? NULL : SideSector (n); }
static inline sector_t *LineBack (const line_t *ld)
{ int n = SIDENUM (ld, 1); return n == -1 ? NULL : SideSector (n); }

static inline int SegSideNum (const seg_t *seg)
{ return linedefs[SEGLINE (seg)].sidenum[SEGSIDE (seg)]; }
static inline sector_t *SegFront (const seg_t *seg)
{ return SideSector (SegSideNum (seg)); }
sector_t *SegBack (const seg_t *seg);
#define SECLINE(sec, i) (&lines[(sec)->lines[i]])
void P_NextValidCount (void);
static inline sector_t *SubSector (const subsector_t *ss)
{ return SegFront (&segs[ss->firstseg]); }



//
// OTHER TYPES
//

// This could be wider for >8 bit display.
// Indeed, true color support is posibble
//  precalculating 24bpp lightmap/colormap LUT.
//  from darkening PLAYPAL to all black.
// Could even us emore than 32 levels.
typedef byte	lighttable_t;	




//
// ?
//
typedef struct drawseg_s
{
    const seg_t*	curline;
    int			x1;
    int			x2;

    fixed_t		scale1;
    fixed_t		scale2;
    fixed_t		scalestep;

    // 0=none, 1=bottom, 2=top, 3=both
    int			silhouette;

    // do not clip sprites above this
    fixed_t		bsilheight;

    // do not clip sprites below this
    fixed_t		tsilheight;
    
    // Pointers to lists for sprite clipping,
    //  all three adjusted so [x1] is first value.
    short*		sprtopclip;		
    short*		sprbottomclip;	
    short*		maskedtexturecol;
    
} drawseg_t;



// A vissprite_t is a thing
//  that will be drawn during a refresh.
// I.e. a sprite object that is partly visible.
typedef struct vissprite_s
{
    // Doubly linked list.
    struct vissprite_s*	prev;
    struct vissprite_s*	next;
    
    int			x1;
    int			x2;

    // for line side calculation
    fixed_t		gx;
    fixed_t		gy;		

    // global bottom / top for silhouette clipping
    fixed_t		gz;
    fixed_t		gzt;

    // horizontal position of x1
    fixed_t		startfrac;
    
    fixed_t		scale;
    
    // negative if flipped
    fixed_t		xiscale;	

    fixed_t		texturemid;
    int			patch;

    // for color translation and shadow draw,
    //  maxbright frames as well
    const lighttable_t*	colormap;
   
    int			mobjflags;
    
} vissprite_t;


//	
// Sprites are patches with a special naming convention
//  so they can be recognized by R_InitSprites.
// The base name is NNNNFx or NNNNFxFx, with
//  x indicating the rotation, x = 0, 1-7.
// The sprite and frame specified by a thing_t
//  is range checked at run time.
// A sprite is a patch_t that is assumed to represent
//  a three dimensional object and may have multiple
//  rotations pre drawn.
// Horizontal flipping is used to save space,
//  thus NNNNF2F5 defines a mirrored patch.
// Some sprites will only have one picture used
// for all views: NNNNF0
//
typedef struct
{
    // If false use 0 for any position.
    // Note: as eight entries are available,
    //  we might as well insert the same name eight times.
    boolean	rotate;

    // Lump to use for view angles 0-7.
    short	lump[8];

    // Flip bit (1 = flip) to use for view angles 0-7.
    byte	flip[8];
    
} spriteframe_t;



//
// A sprite definition:
//  a number of animation frames.
//
typedef struct
{
    int			numframes;
    spriteframe_t*	spriteframes;

} spritedef_t;



//
// Now what is a visplane, anyway?
// 
typedef struct
{
  fixed_t		height;
  int			picnum;
  int			lightlevel;
  int			minx;
  int			maxx;
  
  // leave pads for [minx-1]/[maxx+1]
  
  byte		pad1;
  // Here lies the rub for all
  //  dynamic resize/change of resolution.
  byte		top[SCREENWIDTH];
  byte		pad2;
  byte		pad3;
  // See above.
  byte		bottom[SCREENWIDTH];
  byte		pad4;

} visplane_t;




// Evo port: these tables only hold data while a frame is drawn, so they are kept
// together and lent to the saved game writer (R_ScratchBuffer). Vanilla has 128
// planes and 64 openings per column. The shareware levels stay below 45 planes
// and 1800 openings in total; beyond the limits, planes and walls are left out.
#define MAXVISPLANES	72
#define MAXOPENINGS	(SCREENWIDTH*16)

typedef struct
{
    visplane_t	planes[MAXVISPLANES];
    short	open[MAXOPENINGS];
    drawseg_t	segs[MAXDRAWSEGS];
} rendermem_t;

extern rendermem_t	rendermem;

#define visplanes	(rendermem.planes)
#define openings	(rendermem.open)
#define drawsegs	(rendermem.segs)

#endif
