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
//	Fixed point implementation.
//
#pragma GCC optimize ("O2")            // hot; the rest is built for size
#include "m_fixed.h"

fixed_t FixedDiv (fixed_t a, fixed_t b)
{
    if ((abs (a) >> 14) >= abs (b))
	return (a ^ b) < 0 ? INT_MIN : INT_MAX;
#ifdef __arm__
    // The quotient fits 31 bits. Three 32-bit divisions are much faster than
    // the compiler's 64-bit division: the hardware divides 32 by 32 bits.
    unsigned int n = abs (a), d = abs (b), q, r;

    q = n / d;
    r = n - q * d;
    // Shift in the 16 fraction bits as many at a time as the remainder allows.
    for (int bits = 16; bits; )
    {
	int room = __builtin_clz (r | 1);
	if (room > bits)
	    room = bits;
	if (!room)
	{
	    // The remainder's top bit is set, so d's is too.
	    unsigned int top = r >> 31;
	    r <<= 1;
	    q <<= 1;
	    if (top || r >= d)
	    {
		r -= d;
		q++;
	    }
	    bits--;
	    continue;
	}
	r <<= room;
	q = (q << room) + r / d;
	r %= d;
	bits -= room;
    }
    return (a ^ b) < 0 ? -(int) q : (int) q;
#else
    return ((long long) a << FRACBITS) / b;
#endif
}
