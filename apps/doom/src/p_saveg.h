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
//	Savegame I/O, archiving, persistence.
//
#ifndef __P_SAVEG__
#define __P_SAVEG__

#define SAVESTRINGSIZE 24

const char *P_SaveGameDescription (int slot);
boolean P_OpenSaveGame (int slot);
void P_StartSaveGame (const char *description);
// 0, -1 error, -2 archive full
int P_FinishSaveGame (int slot);

boolean P_ReadSaveGameHeader (void);
void P_WriteSaveGameHeader (void);
boolean P_ReadSaveGameEOF (void);
void P_WriteSaveGameEOF (void);

void P_ArchivePlayers (void);
void P_UnArchivePlayers (void);
void P_ArchiveWorld (void);
void P_UnArchiveWorld (void);
void P_ArchiveThinkers (void);
void P_UnArchiveThinkers (void);
void P_ArchiveSpecials (void);
void P_UnArchiveSpecials (void);

#endif
