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
//	DOOM main program (D_DoomMain) and game loop (D_DoomLoop),
//	plus functions to determine game mode (shareware, registered),
//	parse command line parameters, configure game parameters (turbo),
//	and call the startup functions.
//


#include "port.h"

#include "doomdef.h"
#include "doomstat.h"
#include "dstrings.h"
#include "z_zone.h"
#include "w_wad.h"
#include "s_sound.h"
#include "v_video.h"
#include "f_finale.h"
#include "m_menu.h"
#include "g_game.h"
#include "hu_stuff.h"
#include "wi_stuff.h"
#include "st_stuff.h"
#include "am_map.h"
#include "p_setup.h"
#include "r_local.h"
#include "d_main.h"

// Evo port: startup, main loop and timing for one local player.

boolean         nomonsters;
boolean         respawnparm;
boolean         fastparm;

extern boolean  inhelpscreens;
extern boolean  setsizeneeded;
extern int      showMessages;
void R_ExecuteSetViewSize (void);
void D_DoAdvanceDemo (void);

boolean         advancedemo;
gamestate_t     wipegamestate = GS_DEMOSCREEN;

ticcmd_t        *netcmds;
int             gametic;
int             ticdup = 1;
boolean         singletics;

//
// D_ProcessEvents
// Send all the events of the given timestamp down the responder chain
//
void D_ProcessEvents (void)
{
    event_t*	ev;
	
	
    while ((ev = D_PopEvent()) != NULL)
    {
	if (M_Responder (ev))
	    continue;               // menu ate the event
	G_Responder (ev);
    }
}




//
// D_Display
//  draw current display, possibly wiping it from the previous
//

// wipegamestate can be set to -1 to force a wipe on the next draw

// The 8 key shows the frame rate. Doom has no eighth weapon.
boolean show_fps;

static void DrawFPS (void)
{
    static int frames, since;
    static char text[16] = "-";
    int now = I_GetTimeMS ();

    frames++;
    if (now - since >= 1000)
    {
	int tenths = frames * 10000 / (now - since);
	M_snprintf (text, sizeof (text), "%i.%i", tenths / 10, tenths % 10);
	frames = 0;
	since = now;
    }
    M_WriteText (290, 1, text);
}

void D_Display (void)
{
    static  boolean		viewactivestate = false;
    static  boolean		menuactivestate = false;
    static  boolean		inhelpscreensstate = false;
    static  boolean		fullscreen = false;
    static  int			oldgamestate = -1;
    static  int			borderdrawcount;
    int				nowtime;
    int				tics;
    int				wipestart;
    int				y;
    boolean			done;
    boolean			wipe;
    boolean			redrawsbar;

    if (nodrawers)
    	return;                    // for comparative timing / profiling
		
    redrawsbar = false;
    
    // change the view size if needed
    if (setsizeneeded)
    {
		R_ExecuteSetViewSize ();
		oldgamestate = -1;                      // force background redraw
		borderdrawcount = 3;
    }

    // save the current screen if about to wipe
    if (gamestate != wipegamestate)
		{
		wipe = true;
	    }
    else
    	wipe = false;

    if (gamestate == GS_LEVEL && gametic)
    	HU_Erase();
    
    // do buffered drawing
    switch (gamestate)
    {
      case GS_LEVEL:
		if (!gametic)
			break;
		if (automapactive)
			AM_Drawer ();
		if (wipe || (viewheight != 200 && fullscreen) )
			redrawsbar = true;
		if (inhelpscreensstate && !inhelpscreens)
			redrawsbar = true;              // just put away the help screen
		ST_Drawer (viewheight == 200, redrawsbar );
		fullscreen = viewheight == 200;
		break;

      case GS_INTERMISSION:
		WI_Drawer ();
		break;

      case GS_FINALE:
		F_Drawer ();
		break;

      case GS_DEMOSCREEN:
		D_PageDrawer ();
		break;
    }
    
    // draw buffered stuff to screen
    I_UpdateNoBlit ();
    
    // draw the view directly
    if (gamestate == GS_LEVEL && !automapactive && gametic)
    	R_RenderPlayerView (&players[displayplayer]);

    if (gamestate == GS_LEVEL && gametic)
    	HU_Drawer ();
    
    // clean up border stuff
    if (gamestate != oldgamestate && gamestate != GS_LEVEL)
    	I_SetPalette (W_CacheLumpName (DEH_String("PLAYPAL"),PU_CACHE));

    // see if the border needs to be initially drawn
    if (gamestate == GS_LEVEL && oldgamestate != GS_LEVEL)
    {
		viewactivestate = false;        // view was not active
		R_FillBackScreen ();    // draw the pattern into the back screen
    }

    // see if the border needs to be updated to the screen
    if (gamestate == GS_LEVEL && !automapactive && scaledviewwidth != 320)
    {
		if (menuactive || menuactivestate || !viewactivestate)
			borderdrawcount = 3;
		if (borderdrawcount)
		{
			R_DrawViewBorder ();    // erase old menu stuff
			borderdrawcount--;
		}
    }

    menuactivestate = menuactive;
    viewactivestate = viewactive;
    inhelpscreensstate = inhelpscreens;
    oldgamestate = wipegamestate = gamestate;
    
    // draw pause pic
    if (paused)
    {
		if (automapactive)
			y = 4;
		else
			y = viewwindowy+4;
		V_DrawPatchDirect(viewwindowx + (scaledviewwidth - 68) / 2, y,
							  W_CacheLumpName (DEH_String("M_PAUSE"), PU_CACHE));
    }


    // menus go directly to the screen
    M_Drawer ();          // menu is drawn even on top of everything
    NetUpdate ();         // send out any new accumulation
    if (show_fps)
	DrawFPS ();


    // normal update
    if (!wipe)
    {
	I_FinishUpdate ();              // page flip or blit buffer
	return;
    }
    
    // wipe update: the display still shows the old screen
    I_StartWipe ();
    wipestart = I_GetTime () - 1;

    do
    {
	do
	{
	    nowtime = I_GetTime ();
	    tics = nowtime - wipestart;
	    if (tics <= 0)
		I_Sleep (1);
	} while (tics <= 0);

	wipestart = nowtime;
	done = I_WipeTics (tics);
	I_Sleep (1);
    } while (!done);
}

//
//  DEMO LOOP
//
int             demosequence;
int             pagetic;
char                    *pagename;


//
// D_PageTicker
// Handles timing for warped projection
//
void D_PageTicker (void)
{
    if (--pagetic < 0)
	D_AdvanceDemo ();
}



//
// D_PageDrawer
//
void D_PageDrawer (void)
{
    V_DrawPage (pagename);
}


//
// D_AdvanceDemo
// Called after each demo or intro demosequence finishes
//
void D_AdvanceDemo (void)
{
    advancedemo = true;
}


//
// This cycles through the demo sequences.
// FIXME - version dependend demo numbers?
//
void D_DoAdvanceDemo (void)
{
    players[consoleplayer].playerstate = PST_LIVE;  // not reborn
    advancedemo = false;
    usergame = false;               // no save / end game here
    paused = false;
    gameaction = ga_nothing;

    // The Ultimate Doom executable changed the demo sequence to add
    // a DEMO4 demo.  Final Doom was based on Ultimate, so also
    // includes this change; however, the Final Doom IWADs do not
    // include a DEMO4 lump, so the game bombs out with an error
    // when it reaches this point in the demo sequence.

    // However! There is an alternate version of Final Doom that
    // includes a fixed executable.

    if (gameversion == exe_ultimate || gameversion == exe_final)
      demosequence = (demosequence+1)%7;
    else
      demosequence = (demosequence+1)%6;
    
    switch (demosequence)
    {
      case 0:
	if ( gamemode == commercial )
	    pagetic = TICRATE * 11;
	else
	    pagetic = 170;
	gamestate = GS_DEMOSCREEN;
	pagename = DEH_String("TITLEPIC");
	if ( gamemode == commercial )
	  S_StartMusic(mus_dm2ttl);
	else
	  S_StartMusic (mus_intro);
	break;
      case 1:
	G_DeferedPlayDemo(DEH_String("demo1"));
	break;
      case 2:
	pagetic = 200;
	gamestate = GS_DEMOSCREEN;
	pagename = DEH_String("CREDIT");
	break;
      case 3:
	G_DeferedPlayDemo(DEH_String("demo2"));
	break;
      case 4:
	gamestate = GS_DEMOSCREEN;
	if ( gamemode == commercial)
	{
	    pagetic = TICRATE * 11;
	    pagename = DEH_String("TITLEPIC");
	    S_StartMusic(mus_dm2ttl);
	}
	else
	{
	    pagetic = 200;

	    pagename = "CREDIT";
	}
	break;
      case 5:
	G_DeferedPlayDemo(DEH_String("demo3"));
	break;
        // THE DEFINITIVE DOOM Special Edition demo
      case 6:
	G_DeferedPlayDemo(DEH_String("demo4"));
	break;
    }
}



//
// D_StartTitle
//
void D_StartTitle (void)
{
    gameaction = ga_nothing;
    demosequence = -1;
    D_AdvanceDemo ();
}

//
// Timing
//
int I_GetTime (void)
{
    static int base;
    int ms = I_GetTimeMS ();

    if (!base)
	base = ms;
    // Split, so that this only overflows after weeks.
    ms -= base;
    return ms / 1000 * TICRATE + ms % 1000 * TICRATE / 1000;
}

static void RunTic (void)
{
    ticcmd_t cmds[MAXPLAYERS];

    I_ReadKeys ();
    D_ProcessEvents ();
    memset (cmds, 0, sizeof (cmds));
    M_Ticker ();
    G_BuildTiccmd (&cmds[consoleplayer], gametic);
    if (advancedemo)
	D_DoAdvanceDemo ();
    netcmds = cmds;
    G_Ticker ();
    gametic++;
}

// Run the game up to the present. When the calculator cannot draw 35 frames a
// second the game still runs at full speed, up to a limit.
void TryRunTics (void)
{
    static int last;
    int now, tics;

    if (singletics)
    {
	RunTic ();
	return;
    }
    while ((now = I_GetTime ()) == last)
	I_Sleep (1);
    tics = now - last;
    last = now;
    if (tics > 5)
	tics = 5;
    while (tics--)
	RunTic ();
}

static void IdentifyVersion (void)
{
    if (W_CheckNumForName ("MAP01") >= 0)
    {
	gamemission = doom2;
	gamemode = commercial;
	gameversion = exe_doom_1_9;
	return;
    }
    gamemission = doom;
    gameversion = exe_doom_1_9;
    if (W_CheckNumForName ("E4M1") >= 0)
    {
	gamemode = retail;
	gameversion = exe_ultimate;
    }
    else if (W_CheckNumForName ("E3M1") >= 0)
	gamemode = registered;
    else
	gamemode = shareware;
}

void D_DoomStart (void)
{
    Z_Init ();
    W_Init ();
    IdentifyVersion ();
    modifiedgame = false;

    V_RestoreBuffer ();
    I_SetPalette (W_CacheLumpName ("PLAYPAL", PU_STATIC));
    M_Init ();
    R_Init ();
    P_Init ();
    playeringame[0] = true;
    HU_Init ();
    ST_Init ();
    R_ExecuteSetViewSize ();
    D_StartTitle ();
}

void D_DoomFrame (void)
{
    TryRunTics ();
    D_Display ();
    I_Sleep (1);                // let the OS handle keys and USB
}

void D_DoomMain (void)
{
    D_DoomStart ();
    for (;;)
	D_DoomFrame ();
}

void I_Quit (void)
{
    I_Halt (NULL);
}

void I_Error (const char *error, ...)
{
    static char message[200];
    va_list args;

    va_start (args, error);
    vsnprintf (message, sizeof (message), error, args);
    va_end (args);
    I_Halt (message);
}

boolean M_StringCopy (char *dest, const char *src, size_t dest_size)
{
    size_t len = strlen (src);

    if (len >= dest_size)
	len = dest_size - 1;
    memmove (dest, src, len);
    dest[len] = 0;
    return src[len] == 0;
}
