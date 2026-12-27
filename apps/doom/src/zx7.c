// ZX7 decoder for data made by evoker/tools/zx7.py. Returns the output size.
#pragma GCC optimize ("O2")            // hot; the rest is built for size
#include "zx7.h"

int ZX7_Unpack (byte *dest, const byte *src)
{
    byte *out = dest;
    unsigned int bits = 0, mask = 1;

#define BIT() (mask >>= 1, mask || (bits = *src++, mask = 0x80), (bits & mask) != 0)
    *out++ = *src++;
    for (;;)
    {
        unsigned int length, offset, zeros = 0;

        if (!BIT ())
        {
            *out++ = *src++;
            continue;
        }
        while (!BIT ())
            if (++zeros == 16)
                return out - dest;
        for (length = 1; zeros; zeros--)
            length = length << 1 | BIT ();
        offset = *src++;
        if (offset & 0x80)
        {
            unsigned int high = 0;
            for (int i = 0; i < 4; i++)
                high = high << 1 | BIT ();
            offset = (offset & 0x7f | high << 7) + 128;
        }
        for (length++; length; length--, out++)
            *out = out[-1 - (int) offset];
    }
#undef BIT
}
