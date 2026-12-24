#ifndef EVO_STDBIT_H
#define EVO_STDBIT_H

#include <stdbool.h>

#define __STDC_VERSION_STDBIT_H__ 202311L
#ifndef __STDC_ENDIAN_LITTLE__
#define __STDC_ENDIAN_LITTLE__ __ORDER_LITTLE_ENDIAN__
#endif
#ifndef __STDC_ENDIAN_BIG__
#define __STDC_ENDIAN_BIG__ __ORDER_BIG_ENDIAN__
#endif
#ifndef __STDC_ENDIAN_NATIVE__
#define __STDC_ENDIAN_NATIVE__ __BYTE_ORDER__
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define __EVO_STDBIT_DECLS(SFX, T) \
    unsigned int stdc_leading_zeros_##SFX(T x); \
    unsigned int stdc_leading_ones_##SFX(T x); \
    unsigned int stdc_trailing_zeros_##SFX(T x); \
    unsigned int stdc_trailing_ones_##SFX(T x); \
    unsigned int stdc_first_leading_zero_##SFX(T x); \
    unsigned int stdc_first_leading_one_##SFX(T x); \
    unsigned int stdc_first_trailing_zero_##SFX(T x); \
    unsigned int stdc_first_trailing_one_##SFX(T x); \
    unsigned int stdc_count_zeros_##SFX(T x); \
    unsigned int stdc_count_ones_##SFX(T x); \
    bool stdc_has_single_bit_##SFX(T x); \
    unsigned int stdc_bit_width_##SFX(T x); \
    T stdc_bit_floor_##SFX(T x); \
    T stdc_bit_ceil_##SFX(T x)

__EVO_STDBIT_DECLS(uc, unsigned char);
__EVO_STDBIT_DECLS(us, unsigned short);
__EVO_STDBIT_DECLS(ui, unsigned int);
__EVO_STDBIT_DECLS(ul, unsigned long);
__EVO_STDBIT_DECLS(ull, unsigned long long);

#undef __EVO_STDBIT_DECLS

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
#define __EVO_STDBIT_CPP_UNARY(name) \
    static inline unsigned int stdc_##name(unsigned char x) { return stdc_##name##_uc(x); } \
    static inline unsigned int stdc_##name(unsigned short x) { return stdc_##name##_us(x); } \
    static inline unsigned int stdc_##name(unsigned int x) { return stdc_##name##_ui(x); } \
    static inline unsigned int stdc_##name(unsigned long x) { return stdc_##name##_ul(x); } \
    static inline unsigned int stdc_##name(unsigned long long x) { return stdc_##name##_ull(x); }
__EVO_STDBIT_CPP_UNARY(leading_zeros)
__EVO_STDBIT_CPP_UNARY(leading_ones)
__EVO_STDBIT_CPP_UNARY(trailing_zeros)
__EVO_STDBIT_CPP_UNARY(trailing_ones)
__EVO_STDBIT_CPP_UNARY(first_leading_zero)
__EVO_STDBIT_CPP_UNARY(first_leading_one)
__EVO_STDBIT_CPP_UNARY(first_trailing_zero)
__EVO_STDBIT_CPP_UNARY(first_trailing_one)
__EVO_STDBIT_CPP_UNARY(count_zeros)
__EVO_STDBIT_CPP_UNARY(count_ones)
__EVO_STDBIT_CPP_UNARY(bit_width)
static inline bool stdc_has_single_bit(unsigned char x) { return stdc_has_single_bit_uc(x); }
static inline bool stdc_has_single_bit(unsigned short x) { return stdc_has_single_bit_us(x); }
static inline bool stdc_has_single_bit(unsigned int x) { return stdc_has_single_bit_ui(x); }
static inline bool stdc_has_single_bit(unsigned long x) { return stdc_has_single_bit_ul(x); }
static inline bool stdc_has_single_bit(unsigned long long x) { return stdc_has_single_bit_ull(x); }
#define __EVO_STDBIT_CPP_LEAF(name) \
    static inline unsigned char stdc_##name(unsigned char x) { return stdc_##name##_uc(x); } \
    static inline unsigned short stdc_##name(unsigned short x) { return stdc_##name##_us(x); } \
    static inline unsigned int stdc_##name(unsigned int x) { return stdc_##name##_ui(x); } \
    static inline unsigned long stdc_##name(unsigned long x) { return stdc_##name##_ul(x); } \
    static inline unsigned long long stdc_##name(unsigned long long x) { return stdc_##name##_ull(x); }
__EVO_STDBIT_CPP_LEAF(bit_floor)
__EVO_STDBIT_CPP_LEAF(bit_ceil)
#undef __EVO_STDBIT_CPP_LEAF
#undef __EVO_STDBIT_CPP_UNARY
#else
#define __EVO_STDBIT_GENERIC(name, x) _Generic((x), \
    unsigned char:      name##_uc, \
    unsigned short:     name##_us, \
    unsigned int:       name##_ui, \
    unsigned long:      name##_ul, \
    unsigned long long: name##_ull)(x)

#define stdc_leading_zeros(x)        __EVO_STDBIT_GENERIC(stdc_leading_zeros, x)
#define stdc_leading_ones(x)         __EVO_STDBIT_GENERIC(stdc_leading_ones, x)
#define stdc_trailing_zeros(x)       __EVO_STDBIT_GENERIC(stdc_trailing_zeros, x)
#define stdc_trailing_ones(x)        __EVO_STDBIT_GENERIC(stdc_trailing_ones, x)
#define stdc_first_leading_zero(x)   __EVO_STDBIT_GENERIC(stdc_first_leading_zero, x)
#define stdc_first_leading_one(x)    __EVO_STDBIT_GENERIC(stdc_first_leading_one, x)
#define stdc_first_trailing_zero(x)  __EVO_STDBIT_GENERIC(stdc_first_trailing_zero, x)
#define stdc_first_trailing_one(x)   __EVO_STDBIT_GENERIC(stdc_first_trailing_one, x)
#define stdc_count_zeros(x)          __EVO_STDBIT_GENERIC(stdc_count_zeros, x)
#define stdc_count_ones(x)           __EVO_STDBIT_GENERIC(stdc_count_ones, x)
#define stdc_has_single_bit(x)       __EVO_STDBIT_GENERIC(stdc_has_single_bit, x)
#define stdc_bit_width(x)            __EVO_STDBIT_GENERIC(stdc_bit_width, x)
#define stdc_bit_floor(x)            __EVO_STDBIT_GENERIC(stdc_bit_floor, x)
#define stdc_bit_ceil(x)             __EVO_STDBIT_GENERIC(stdc_bit_ceil, x)
#endif

#endif
