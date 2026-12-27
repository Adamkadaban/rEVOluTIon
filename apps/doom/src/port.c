// Evo port: calculator back end. The host test build replaces this file.
#include <stdarg.h>

#include "evo_runtime.h"
#include "evo_keys.h"
#include "port.h"
#include "doomkeys.h"

#undef key_down                         // AppAPI has a member of this name

static AppAPI *api;

// Scancodes are 1 + 8 * row + column of the key matrix.
static const struct { byte scan; byte key; } keymap[] = {
    { K_UP, KEY_UPARROW }, { K_DOWN, KEY_DOWNARROW },
    { K_LEFT, KEY_LEFTARROW }, { K_RIGHT, KEY_RIGHTARROW },
    { K_2ND, KEY_FIRE }, { K_ALPHA, KEY_USE }, { K_ENTER, KEY_ENTER },
    { K_MODE, KEY_RSHIFT },                     // run
    { K_DEL, KEY_BACKSPACE },
    { 40, KEY_STRAFE_L }, { 32, KEY_STRAFE_R }, // x/T and STAT
    { K_CLEAR, KEY_ESCAPE }, { K_F1, KEY_ESCAPE },
    { K_F2, KEY_F2 }, { K_F3, KEY_F3 },         // save, load
    { K_F4, KEY_F11 },                          // gamma
    { K_F5, KEY_TAB },                          // automap
    { 11, '+' }, { 12, '-' },                   // automap zoom
    { K_D0, '0' }, { K_D1, '1' }, { K_D2, '2' }, { K_D3, '3' }, { K_D4, '4' },
    { K_D5, '5' }, { K_D6, '6' }, { K_D7, '7' }, { K_D8, '8' }, { K_D9, '9' },
};
#define NUMMAPPED (sizeof (keymap) / sizeof (*keymap))
static EvoKeys keys;

static void PostKey (int i, int down)
{
    event_t ev;

    if (keymap[i].scan == K_D8 && down)
        show_fps = !show_fps;
    memset (&ev, 0, sizeof (ev));
    ev.type = down ? ev_keydown : ev_keyup;
    ev.data1 = ev.data2 = keymap[i].key;
    D_PostEvent (&ev);
}

void I_PlatformInit (void)
{
    api = evo_api ();
}

void *I_FindFile (const char *name, unsigned int *size)
{
    return (void *) api->file_find (name, size);
}

int I_WriteFile (const char *name, const void *data, unsigned int size)
{
    return api->file_write (name, data, size);
}

void I_ReadKeys (void)
{
    evo_keys_scan (api, &keys);
    for (unsigned i = 0; i < NUMMAPPED; i++)
    {
        if (evo_key_pressed (&keys, keymap[i].scan))
            PostKey (i, 1);
        else if (evo_key_released (&keys, keymap[i].scan))
            PostKey (i, 0);
    }
    if (keys.quit)
        I_Quit ();
}

int I_GetTimeMS (void)
{
    return (int) api->ticks ();
}

void I_Sleep (int ms)
{
    api->delay_ms (ms);
}

unsigned short *I_Display (void)
{
    return (unsigned short *) api->fb;
}

void *I_AllocZone (int *size)
{
    *size = (int) (evo_heap_largest_free () & ~15u);
    return malloc (*size);
}

void I_Halt (const char *message)
{
    if (message)
    {
        char line[41];
        int y = 80;

        api->clear (0);
        api->draw_text_center (160, 40, "DOOM", 0xF800, 3);
        while (*message && y < 200)
        {
            unsigned n = strlen (message);
            if (n > 40)
            {
                for (n = 40; n > 20 && message[n] != ' '; n--) ;
            }
            memcpy (line, message, n);
            line[n] = 0;
            api->draw_text_center (160, y, line, 0xFFFF, 1);
            message += n;
            while (*message == ' ') message++;
            y += 14;
        }
        api->draw_text_center (160, 216, "PRESS A KEY", 0x8410, 1);
        api->delay_ms (500);
        for (int i = 0; i < 16; i++) api->poll_key ();
        api->wait_key ();
    }
    exit (0);
}

int main (void)
{
    extern void D_DoomMain (void);

    I_PlatformInit ();
    D_DoomMain ();
    return 0;
}
