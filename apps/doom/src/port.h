// Evo port: the small part of Chocolate Doom's system layer the game needs.
#ifndef __PORT__
#define __PORT__

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doomtype.h"
#include "d_event.h"
#include "d_ticcmd.h"
#include "doomkeys.h"

// The calculator, the WAD files and the CPU are all little endian.
#define SHORT(x) ((signed short) (x))
#define LONG(x) ((signed int) (x))

// Startup chatter and debug messages have nowhere to go.
#undef printf
#define printf(...) ((void) 0)
#undef fprintf
#define fprintf(...) ((void) 0)

// Dehacked is not supported.
#define DEH_String(x) (x)
#define DEH_printf printf
#define DEH_snprintf snprintf

#define deh_initial_health      100
#define deh_initial_bullets     50
#define deh_max_health          200
#define deh_max_armor           200
#define deh_green_armor_class   1
#define deh_blue_armor_class    2
#define deh_max_soulsphere      200
#define deh_soulsphere_health   100
#define deh_megasphere_health   200
#define deh_god_mode_health     100
#define deh_idfa_armor          200
#define deh_idfa_armor_class    2
#define deh_idkfa_armor         200
#define deh_idkfa_armor_class   2
#define deh_bfg_cells_per_shot  40
#define deh_species_infighting  0

#define SCREENWIDTH  320
#define SCREENHEIGHT 200
#define TICRATE 35
#define BACKUPTICS 4

// port.c: things that differ between the calculator and the host test build
void I_PlatformInit (void);
void *I_FindFile (const char *name, unsigned int *size);
int I_WriteFile (const char *name, const void *data, unsigned int size);
void I_ReadKeys (void);
void I_Halt (const char *message) __attribute__((noreturn));
int I_GetTimeMS (void);
void I_Sleep (int ms);
unsigned short *I_Display (void);       // 320x240 RGB565
void *I_AllocZone (int *size);

// i_video.c
extern byte I_VideoBuffer[SCREENWIDTH * SCREENHEIGHT];
void I_SetPalette (const byte *palette);
int I_GetPaletteIndex (int r, int g, int b);
void I_FinishUpdate (void);
void I_StartWipe (void);
boolean I_WipeTics (int tics);
extern int usegamma;

// system
extern boolean show_fps;
void M_WriteText (int x, int y, char *string);
int I_GetTime (void);
void I_Error (const char *error, ...) __attribute__((noreturn));
void I_Quit (void) __attribute__((noreturn));
#define I_UpdateNoBlit()
#define I_Tactile(on, off, total)

// d_loop
extern int gametic, ticdup;
extern boolean singletics;
void TryRunTics (void);
#define NetUpdate()

// There is no command line.
#define M_CheckParm(check) 0
#define M_ParmExists(check) false

boolean M_StringCopy (char *dest, const char *src, size_t dest_size);
#define M_snprintf snprintf

// Fixed controls in doomkeys.h codes. port.c maps the calculator's keys.
#define NUMKEYS 256
#define key_up                  KEY_UPARROW
#define key_down                KEY_DOWNARROW
#define key_left                KEY_LEFTARROW
#define key_right               KEY_RIGHTARROW
#define key_strafeleft          KEY_STRAFE_L
#define key_straferight         KEY_STRAFE_R
#define key_strafe              KEY_RALT
#define key_speed               KEY_RSHIFT
#define key_fire                KEY_FIRE
#define key_use                 KEY_USE
#define key_pause               KEY_PAUSE
#define key_spy                 KEY_F12
#define key_prevweapon          '9'
#define key_nextweapon          '0'
#define key_map_toggle          KEY_TAB
#define key_map_north           KEY_UPARROW
#define key_map_south           KEY_DOWNARROW
#define key_map_west            KEY_LEFTARROW
#define key_map_east            KEY_RIGHTARROW
#define key_map_zoomin          '+'
#define key_map_zoomout         '-'
#define key_map_maxzoom         '*'
#define key_map_follow          KEY_BACKSPACE
#define key_map_grid            '/'
#define key_map_mark            '.'
#define key_map_clearmark       ','
#define key_menu_activate       KEY_ESCAPE
#define key_menu_up             KEY_UPARROW
#define key_menu_down           KEY_DOWNARROW
#define key_menu_left           KEY_LEFTARROW
#define key_menu_right          KEY_RIGHTARROW
#define key_menu_forward        KEY_ENTER
#define key_menu_back           KEY_BACKSPACE
#define key_menu_confirm        KEY_ENTER
#define key_menu_abort          KEY_BACKSPACE
#define key_menu_help           KEY_F1
#define key_menu_save           KEY_F2
#define key_menu_load           KEY_F3
#define key_menu_detail         KEY_F5
#define key_menu_qsave          KEY_F6
#define key_menu_endgame        KEY_F7
#define key_menu_messages       KEY_F8
#define key_menu_qload          KEY_F9
#define key_menu_quit           KEY_F10
#define key_menu_gamma          KEY_F11
#define key_menu_incscreen      KEY_PGUP
#define key_menu_decscreen      KEY_PGDN
#define key_message_refresh     KEY_HOME
#define key_multi_msg           KEY_INS

#endif
