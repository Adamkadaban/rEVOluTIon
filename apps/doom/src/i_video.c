// Evo port: 320x200 indexed screen to the 320x240 RGB565 display.
//
// Doom was drawn for 320x200 on a 4:3 screen, so stretching it by 6/5 fills
// the calculator's display with the intended shape. Every fifth row doubles.
#pragma GCC optimize ("O2")            // hot; the rest is built for size
#include "port.h"
#include "m_random.h"

byte I_VideoBuffer[SCREENWIDTH * SCREENHEIGHT];
int usegamma;

static unsigned short palette565[256];
static byte palette888[256][3];

static short wipe_y[SCREENWIDTH / 2];

extern const byte gammatable[5][256];

void I_SetPalette (const byte *palette)
{
    const byte *gamma = gammatable[usegamma];

    for (int i = 0; i < 256; i++)
    {
        int r = gamma[*palette++], g = gamma[*palette++], b = gamma[*palette++];
        palette888[i][0] = r;
        palette888[i][1] = g;
        palette888[i][2] = b;
        palette565[i] = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
    }
}

int I_GetPaletteIndex (int r, int g, int b)
{
    int best = 0, best_diff = 0x7fffffff;

    for (int i = 0; i < 256; i++)
    {
        int dr = r - palette888[i][0], dg = g - palette888[i][1], db = b - palette888[i][2];
        int diff = dr * dr + dg * dg + db * db;
        if (diff < best_diff)
        {
            best = i;
            best_diff = diff;
        }
    }
    return best;
}

void I_FinishUpdate (void)
{
    const byte *src = I_VideoBuffer;
    unsigned int *out = (unsigned int *) I_Display ();
    const unsigned short *pal = palette565;

    for (int y = 0; y < SCREENHEIGHT; y++)
    {
        unsigned int *row = out;
        for (int x = 0; x < SCREENWIDTH / 4; x++, src += 4, out += 2)
        {
            unsigned int pixels = *(const unsigned int *) src;
            out[0] = pal[pixels & 255] | (unsigned int) pal[pixels >> 8 & 255] << 16;
            out[1] = pal[pixels >> 16 & 255] | (unsigned int) pal[pixels >> 24] << 16;
        }
        if (y % 5 == 4)
        {
            memcpy (out, row, SCREENWIDTH * 2);
            out += SCREENWIDTH / 2;
        }
    }
}

// The screen melt. The old picture is still on the display, so its columns
// slide down there and the new picture fills in from I_VideoBuffer. Vanilla
// needs three more 64 KB screens for this.

#define DISPLAYROW(y) ((y) * 6 / 5)

void I_StartWipe (void)
{
    int y = -(M_Random () % 16);

    wipe_y[0] = y;
    // Vanilla draws a random number for all 320 columns and uses half.
    for (int i = 1; i < SCREENWIDTH; i++)
    {
        y += (M_Random () % 3) - 1;
        if (y > 0)
            y = 0;
        else if (y == -16)
            y = -15;
        if (i < SCREENWIDTH / 2)
            wipe_y[i] = y;
    }
}

boolean I_WipeTics (int tics)
{
    unsigned int *display = (unsigned int *) I_Display ();
    const int pitch = SCREENWIDTH / 2;
    boolean done = true;

    for (int i = 0; i < SCREENWIDTH / 2; i++)
    {
        int from = wipe_y[i], to = from;

        for (int t = 0; t < tics && to < SCREENHEIGHT; t++)
        {
            if (to < 0)
                to++;
            else
                to += to < 16 ? to + 1 : 8;
            done = false;
        }
        if (to > SCREENHEIGHT)
            to = SCREENHEIGHT;
        wipe_y[i] = to;
        if (to <= 0)
            continue;
        if (from < 0)
            from = 0;

        int top = DISPLAYROW (from), bottom = DISPLAYROW (to);
        unsigned int *column = display + i;
        for (int y = 239; y >= bottom; y--)
            column[y * pitch] = column[(y - bottom + top) * pitch];
        for (int y = top; y < bottom; y++)
        {
            // Rows 5 and 6 of each group of six show the same Doom row.
            const byte *src = I_VideoBuffer + (y - y / 6 - (y % 6 == 5)) * SCREENWIDTH + i * 2;
            column[y * pitch] = palette565[src[0]] | (unsigned int) palette565[src[1]] << 16;
        }
    }
    return done;
}
