/* C23 bit utilities for unsigned integer types. */
#include <limits.h>
#include <stdbit.h>

#define EVO_BITS(T) ((unsigned)(sizeof(T) * CHAR_BIT))

static unsigned lz64(unsigned long long v)
{
    return v ? (unsigned)__builtin_clzll(v) : 64u;
}

static unsigned tz64(unsigned long long v)
{
    return v ? (unsigned)__builtin_ctzll(v) : 64u;
}

static unsigned pop64(unsigned long long v)
{
    return (unsigned)__builtin_popcountll(v);
}

#define EVO_DEFINE_STDBIT(T, SFX)                                             \
    unsigned int stdc_leading_zeros_##SFX(T x)                                \
    {                                                                         \
        unsigned w = EVO_BITS(T);                                             \
        unsigned long long v = (unsigned long long)x;                         \
        return v ? lz64(v) - (64u - w) : w;                                   \
    }                                                                         \
    unsigned int stdc_leading_ones_##SFX(T x)                                 \
    {                                                                         \
        unsigned w = EVO_BITS(T);                                             \
        unsigned long long v = (unsigned long long)x;                         \
        unsigned long long mask = w == 64 ? ~0ULL : ((1ULL << w) - 1ULL);     \
        unsigned long long inv = ~v & mask;                                   \
        return inv ? lz64(inv) - (64u - w) : w;                               \
    }                                                                         \
    unsigned int stdc_trailing_zeros_##SFX(T x)                               \
    {                                                                         \
        unsigned w = EVO_BITS(T);                                             \
        unsigned long long v = (unsigned long long)x;                         \
        return v ? tz64(v) : w;                                               \
    }                                                                         \
    unsigned int stdc_trailing_ones_##SFX(T x)                                \
    {                                                                         \
        unsigned w = EVO_BITS(T);                                             \
        unsigned long long v = (unsigned long long)x;                         \
        unsigned long long mask = w == 64 ? ~0ULL : ((1ULL << w) - 1ULL);     \
        unsigned long long inv = ~v & mask;                                   \
        return inv ? tz64(inv) : w;                                           \
    }                                                                         \
    unsigned int stdc_first_leading_zero_##SFX(T x)                           \
    {                                                                         \
        unsigned w = EVO_BITS(T);                                             \
        unsigned long long v = (unsigned long long)x;                         \
        unsigned long long mask = w == 64 ? ~0ULL : ((1ULL << w) - 1ULL);     \
        unsigned long long inv = ~v & mask;                                   \
        return inv ? (lz64(inv) - (64u - w)) + 1u : 0u;                       \
    }                                                                         \
    unsigned int stdc_first_leading_one_##SFX(T x)                            \
    {                                                                         \
        unsigned w = EVO_BITS(T);                                             \
        unsigned long long v = (unsigned long long)x;                         \
        return v ? (lz64(v) - (64u - w)) + 1u : 0u;                           \
    }                                                                         \
    unsigned int stdc_first_trailing_zero_##SFX(T x)                          \
    {                                                                         \
        unsigned w = EVO_BITS(T);                                             \
        unsigned long long v = (unsigned long long)x;                         \
        unsigned long long mask = w == 64 ? ~0ULL : ((1ULL << w) - 1ULL);     \
        unsigned long long inv = ~v & mask;                                   \
        return inv ? tz64(inv) + 1u : 0u;                                     \
    }                                                                         \
    unsigned int stdc_first_trailing_one_##SFX(T x)                           \
    {                                                                         \
        unsigned long long v = (unsigned long long)x;                         \
        return v ? tz64(v) + 1u : 0u;                                         \
    }                                                                         \
    unsigned int stdc_count_zeros_##SFX(T x)                                  \
    {                                                                         \
        return EVO_BITS(T) - pop64((unsigned long long)x);                    \
    }                                                                         \
    unsigned int stdc_count_ones_##SFX(T x)                                   \
    {                                                                         \
        return pop64((unsigned long long)x);                                  \
    }                                                                         \
    bool stdc_has_single_bit_##SFX(T x)                                       \
    {                                                                         \
        unsigned long long v = (unsigned long long)x;                         \
        return v && !(v & (v - 1u));                                          \
    }                                                                         \
    unsigned int stdc_bit_width_##SFX(T x)                                    \
    {                                                                         \
        unsigned long long v = (unsigned long long)x;                         \
        return v ? 64u - lz64(v) : 0u;                                        \
    }                                                                         \
    T stdc_bit_floor_##SFX(T x)                                               \
    {                                                                         \
        unsigned long long v = (unsigned long long)x;                         \
        return v ? (T)(1ULL << (63u - lz64(v))) : (T)0;                       \
    }                                                                         \
    T stdc_bit_ceil_##SFX(T x)                                                \
    {                                                                         \
        unsigned long long v = (unsigned long long)x;                         \
        if (v <= 1ULL) return (T)1;                                           \
        unsigned shift = 64u - lz64(v - 1u);                                  \
        return shift < 64u ? (T)(1ULL << shift) : (T)0;                       \
    }

EVO_DEFINE_STDBIT(unsigned char, uc)
EVO_DEFINE_STDBIT(unsigned short, us)
EVO_DEFINE_STDBIT(unsigned int, ui)
EVO_DEFINE_STDBIT(unsigned long, ul)
EVO_DEFINE_STDBIT(unsigned long long, ull)

#undef EVO_DEFINE_STDBIT
