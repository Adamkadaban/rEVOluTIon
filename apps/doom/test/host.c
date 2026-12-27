/* Headless host build of the game. Plays a built-in demo and writes one line
 * of state and a screen hash per frame, to compare with the original engine.
 *
 * usage: host DATA_DIR DEMO TRACE_FILE
 *        host DATA_DIR levels          memory use of every level */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port.h"
#undef printf
#undef fprintf
#include "doomstat.h"
#include "g_game.h"
#include "m_random.h"
#include "p_local.h"
#include "p_tick.h"
#include "r_local.h"
#include "z_zone.h"

static const char *data_dir;
static unsigned short display[320 * 240];
static int ms;
static int zone_kb = 400;

void I_PlatformInit (void) { }
void I_ReadKeys (void) { }
int I_GetTimeMS (void) { return ms; }
void I_Sleep (int n) { ms += n; }
unsigned short *I_Display (void) { return display; }
void *I_AllocZone (int *size) { *size = zone_kb * 1024; return calloc (1, *size); }

void *I_FindFile (const char *name, unsigned int *size)
{
    char path[512];
    FILE *f;
    void *data;

    snprintf (path, sizeof (path), "%s/%s.bin", data_dir, name);
    if (!(f = fopen (path, "rb")))
        return NULL;
    fseek (f, 0, SEEK_END);
    *size = ftell (f);
    rewind (f);
    data = malloc (*size);
    if (fread (data, 1, *size, f) != *size)
        abort ();
    fclose (f);
    return data;
}

static int save_size;
int I_WriteFile (const char *name, const void *data, unsigned int size)
{
    char path[512];
    FILE *f;

    snprintf (path, sizeof (path), "%s/%s.bin", data_dir, name);
    if (!(f = fopen (path, "wb")))
        return -1;
    fwrite (data, 1, size, f);
    save_size = size;
    fclose (f);
    return 0;
}

void I_Halt (const char *message)
{
    fflush (NULL);
    if (message)
        printf ("%s\n", message);
    exit (message && strncmp (message, "Timed", 5) ? 1 : 0);
}

static int G_TestSave (const char *name)
{
    extern void G_DoSaveGame (void);
    G_DoSaveGame ();
    return save_size;
}

static unsigned hash (const unsigned char *p, int n)
{
    unsigned h = 2166136261u;
    while (n--) h = (h ^ *p++) * 16777619u;
    return h;
}

extern int rndindex, prndindex;
extern boolean advancedemo;
extern visplane_t *lastvisplane;
extern short *lastopening;
extern drawseg_t *ds_p;
void D_DoomStart (void);
void D_DoomFrame (void);

/* Load each level with the most monsters, look around, and report how much of
 * the zone is left. The zone needs the largest "used" value and some room for
 * missiles, puffs, doors and lifts. */
static int levels (void)
{
    static const char *const names[] = { "DOOMS0" };
    int fixed = zone_kb * 1024 - Z_FreeMemory (), worst = 0;

    printf ("zone used at startup: %d\n", fixed);
    for (int map = 1; map <= 9; map++)
    {
        int used, planes = 0, open = 0, segs = 0, things = 0;

        G_InitNew (sk_hard, 1, map);
        used = zone_kb * 1024 - Z_FreeMemory ();
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
            things++;
        singletics = true;
        for (int i = 0; i < 700; i++)
        {
            /* Visit every thing's position to see many views. */
            thinker_t *th = thinkercap.next;
            for (int k = 0; th != &thinkercap && k < i / 2; k++) th = th->next;
            D_DoomFrame ();
            if (th != &thinkercap && th->function.acp1 == (actionf_p1) P_MobjThinker)
            {
                mobj_t *mo = (mobj_t *) th, *me = players[0].mo;
                players[0].cheats |= CF_GODMODE;
                if (mo != me && !(mo->flags & (MF_NOBLOCKMAP | MF_NOSECTOR))
                    && (P_CheckPosition (me, mo->x, mo->y), tmceilingz - tmfloorz >= me->height)
                    && P_TeleportMove (me, mo->x, mo->y))
                    me->z = me->floorz;
                me->angle += ANG45;
            }
            if (lastvisplane - visplanes > planes) planes = lastvisplane - visplanes;
            if (lastopening - openings > open) open = lastopening - openings;
            if (ds_p - drawsegs > segs) segs = ds_p - drawsegs;
        }
        printf ("E1M%d: used %6d, thinkers %3d, peak visplanes %3d openings %5d drawsegs %3d, save %d\n",
                map, used, things, planes, open, segs, G_TestSave (names[0]));
        if (used > worst) worst = used;
    }
    printf ("largest: %d\n", worst);
    return 0;
}

int main (int argc, char **argv)
{
    int n = 0, dump = getenv ("DUMP") ? atoi (getenv ("DUMP")) : -1;
    FILE *out;

    if (argc < 3)
        return 2;
    data_dir = argv[1];
    if (getenv ("ZONE_KB")) zone_kb = atoi (getenv ("ZONE_KB"));
    if (!strcmp (argv[2], "levels"))
    {
        D_DoomStart ();
        advancedemo = false;
        return levels ();
    }
    out = fopen (argv[3], "w");
    D_DoomStart ();
    advancedemo = false;                /* skip the title page */
    G_TimeDemo (argv[2]);
    for (;; n++)
    {
        mobj_t *mo;
        D_DoomFrame ();
        if (n == dump)
        {
            FILE *f = fopen (getenv ("DUMPFILE"), "wb");
            fwrite (I_VideoBuffer, 1, 64000, f);
            fclose (f);
        }
        mo = gamestate == GS_LEVEL ? players[0].mo : NULL;
        fprintf (out, "%d %d %d %08x rnd %d %d pos %d %d %d hp %d\n", n, gametic, gamestate,
                 hash (I_VideoBuffer, 64000), rndindex, prndindex, mo ? mo->x : 0,
                 mo ? mo->y : 0, mo ? (int) mo->angle : 0, players[0].health);
    }
}
