// Evo port: archive files made by mkwad.py.
#include "port.h"
#include "w_wad.h"
#include "zx7.h"

const lumpinfo_t *lumpinfo;
unsigned int numlumps;
const byte *wadfiles[8];

void W_Init (void)
{
    unsigned int size = 0, build = 0, count = 0;
    char name[] = "DOOMA";
    const unsigned int *trailer = NULL;

    for (; count < 8; count++)
    {
        const unsigned int *file;

        name[4] = 'A' + count;
        file = I_FindFile (name, &size);
        if (!file || size < 24 || memcmp (file, "EWD1", 4) || (count && file[1] != build))
            break;
        build = file[1];
        wadfiles[count] = (const byte *) file;
        trailer = (const unsigned int *) ((const byte *) file + size - 16);
        if (trailer[2] == count + 1 && trailer[0] >> 24 <= count
            && (trailer[0] & 0xffffff) + trailer[1] * sizeof (lumpinfo_t) < 0x1000000)
        {
            lumpinfo = (const lumpinfo_t *) (wadfiles[trailer[0] >> 24] + (trailer[0] & 0xffffff));
            numlumps = trailer[1];
            return;
        }
    }
    if (!count)
        I_Error ("Game data is not installed. Run the installer with --doom and your WAD file.");
    I_Error ("Game data is incomplete. Install the WAD file again.");
}

int W_CheckNumForName (const char *name)
{
    union { char s[9]; unsigned int w[2]; } key;
    int i;

    memset (&key, 0, sizeof (key));
    for (i = 0; i < 8 && name[i]; i++)
        key.s[i] = name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i];

    // Backwards, so the last lump of a name wins.
    for (i = numlumps - 1; i >= 0; i--)
    {
        const unsigned int *w = (const unsigned int *) lumpinfo[i].name;
        if (w[0] == key.w[0] && w[1] == key.w[1])
            return i;
    }
    return -1;
}

int W_GetNumForName (const char *name)
{
    int i = W_CheckNumForName (name);

    if (i < 0)
        I_Error ("W_GetNumForName: %.8s not found!", name);
    return i;
}

int W_Unpack (const byte *src, void *dest, int max)
{
    int size = *(const int *) src;

    if (size > max || ZX7_Unpack (dest, src + 4) != size)
        I_Error ("Game data is damaged. Install the WAD file again.");
    return size;
}
