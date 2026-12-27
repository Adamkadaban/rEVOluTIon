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
//	Fixed point arithemtics, implementation.
//
#ifndef __M_FIXED__
#define __M_FIXED__

#include <limits.h>
#include <stdlib.h>

#define FRACBITS		16
#define FRACUNIT		(1<<FRACBITS)

typedef int fixed_t;

static inline fixed_t FixedMul (fixed_t a, fixed_t b)
{
    return ((long long) a * b) >> FRACBITS;
}

fixed_t FixedDiv (fixed_t a, fixed_t b);

#endif
