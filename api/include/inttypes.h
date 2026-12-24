#ifndef EVO_INTTYPES_H
#define EVO_INTTYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    intmax_t quot;
    intmax_t rem;
} imaxdiv_t;

intmax_t  imaxabs(intmax_t n);
imaxdiv_t imaxdiv(intmax_t numer, intmax_t denom);
intmax_t  strtoimax(const char *__restrict s, char **__restrict end, int base);
uintmax_t strtoumax(const char *__restrict s, char **__restrict end, int base);

#ifdef __cplusplus
}
#endif

/* Fixed-width and pointer format strings for this target ABI. */
#if defined(__INT8_FMTd__)
#define PRId8  __INT8_FMTd__
#define PRIi8  __INT8_FMTi__
#define PRIo8  __UINT8_FMTo__
#define PRIu8  __UINT8_FMTu__
#define PRIx8  __UINT8_FMTx__
#define PRIX8  __UINT8_FMTX__
#define PRId16 __INT16_FMTd__
#define PRIi16 __INT16_FMTi__
#define PRIo16 __UINT16_FMTo__
#define PRIu16 __UINT16_FMTu__
#define PRIx16 __UINT16_FMTx__
#define PRIX16 __UINT16_FMTX__
#define PRId32 __INT32_FMTd__
#define PRIi32 __INT32_FMTi__
#define PRIo32 __UINT32_FMTo__
#define PRIu32 __UINT32_FMTu__
#define PRIx32 __UINT32_FMTx__
#define PRIX32 __UINT32_FMTX__
#define PRId64 __INT64_FMTd__
#define PRIi64 __INT64_FMTi__
#define PRIo64 __UINT64_FMTo__
#define PRIu64 __UINT64_FMTu__
#define PRIx64 __UINT64_FMTx__
#define PRIX64 __UINT64_FMTX__
#define PRIdFAST8  __INT_FAST8_FMTd__
#define PRIiFAST8  __INT_FAST8_FMTi__
#define PRIoFAST8  __UINT_FAST8_FMTo__
#define PRIuFAST8  __UINT_FAST8_FMTu__
#define PRIxFAST8  __UINT_FAST8_FMTx__
#define PRIXFAST8  __UINT_FAST8_FMTX__
#define PRIdFAST16 __INT_FAST16_FMTd__
#define PRIiFAST16 __INT_FAST16_FMTi__
#define PRIoFAST16 __UINT_FAST16_FMTo__
#define PRIuFAST16 __UINT_FAST16_FMTu__
#define PRIxFAST16 __UINT_FAST16_FMTx__
#define PRIXFAST16 __UINT_FAST16_FMTX__
#define PRIdFAST32 __INT_FAST32_FMTd__
#define PRIiFAST32 __INT_FAST32_FMTi__
#define PRIoFAST32 __UINT_FAST32_FMTo__
#define PRIuFAST32 __UINT_FAST32_FMTu__
#define PRIxFAST32 __UINT_FAST32_FMTx__
#define PRIXFAST32 __UINT_FAST32_FMTX__
#define PRIdFAST64 __INT_FAST64_FMTd__
#define PRIiFAST64 __INT_FAST64_FMTi__
#define PRIoFAST64 __UINT_FAST64_FMTo__
#define PRIuFAST64 __UINT_FAST64_FMTu__
#define PRIxFAST64 __UINT_FAST64_FMTx__
#define PRIXFAST64 __UINT_FAST64_FMTX__
#define PRIdLEAST8  __INT_LEAST8_FMTd__
#define PRIiLEAST8  __INT_LEAST8_FMTi__
#define PRIoLEAST8  __UINT_LEAST8_FMTo__
#define PRIuLEAST8  __UINT_LEAST8_FMTu__
#define PRIxLEAST8  __UINT_LEAST8_FMTx__
#define PRIXLEAST8  __UINT_LEAST8_FMTX__
#define PRIdLEAST16 __INT_LEAST16_FMTd__
#define PRIiLEAST16 __INT_LEAST16_FMTi__
#define PRIoLEAST16 __UINT_LEAST16_FMTo__
#define PRIuLEAST16 __UINT_LEAST16_FMTu__
#define PRIxLEAST16 __UINT_LEAST16_FMTx__
#define PRIXLEAST16 __UINT_LEAST16_FMTX__
#define PRIdLEAST32 __INT_LEAST32_FMTd__
#define PRIiLEAST32 __INT_LEAST32_FMTi__
#define PRIoLEAST32 __UINT_LEAST32_FMTo__
#define PRIuLEAST32 __UINT_LEAST32_FMTu__
#define PRIxLEAST32 __UINT_LEAST32_FMTx__
#define PRIXLEAST32 __UINT_LEAST32_FMTX__
#define PRIdLEAST64 __INT_LEAST64_FMTd__
#define PRIiLEAST64 __INT_LEAST64_FMTi__
#define PRIoLEAST64 __UINT_LEAST64_FMTo__
#define PRIuLEAST64 __UINT_LEAST64_FMTu__
#define PRIxLEAST64 __UINT_LEAST64_FMTx__
#define PRIXLEAST64 __UINT_LEAST64_FMTX__
#define PRIdMAX __INTMAX_FMTd__
#define PRIiMAX __INTMAX_FMTi__
#define PRIoMAX __UINTMAX_FMTo__
#define PRIuMAX __UINTMAX_FMTu__
#define PRIxMAX __UINTMAX_FMTx__
#define PRIXMAX __UINTMAX_FMTX__
#define PRIdPTR __INTPTR_FMTd__
#define PRIiPTR __INTPTR_FMTi__
#define PRIoPTR __UINTPTR_FMTo__
#define PRIuPTR __UINTPTR_FMTu__
#define PRIxPTR __UINTPTR_FMTx__
#define PRIXPTR __UINTPTR_FMTX__
#define SCNd8  __INT8_FMTd__
#define SCNi8  __INT8_FMTi__
#define SCNo8  __UINT8_FMTo__
#define SCNu8  __UINT8_FMTu__
#define SCNx8  __UINT8_FMTx__
#define SCNd16 __INT16_FMTd__
#define SCNi16 __INT16_FMTi__
#define SCNo16 __UINT16_FMTo__
#define SCNu16 __UINT16_FMTu__
#define SCNx16 __UINT16_FMTx__
#define SCNd32 __INT32_FMTd__
#define SCNi32 __INT32_FMTi__
#define SCNo32 __UINT32_FMTo__
#define SCNu32 __UINT32_FMTu__
#define SCNx32 __UINT32_FMTx__
#define SCNd64 __INT64_FMTd__
#define SCNi64 __INT64_FMTi__
#define SCNo64 __UINT64_FMTo__
#define SCNu64 __UINT64_FMTu__
#define SCNx64 __UINT64_FMTx__
#define SCNdFAST8  __INT_FAST8_FMTd__
#define SCNiFAST8  __INT_FAST8_FMTi__
#define SCNoFAST8  __UINT_FAST8_FMTo__
#define SCNuFAST8  __UINT_FAST8_FMTu__
#define SCNxFAST8  __UINT_FAST8_FMTx__
#define SCNdFAST16 __INT_FAST16_FMTd__
#define SCNiFAST16 __INT_FAST16_FMTi__
#define SCNoFAST16 __UINT_FAST16_FMTo__
#define SCNuFAST16 __UINT_FAST16_FMTu__
#define SCNxFAST16 __UINT_FAST16_FMTx__
#define SCNdFAST32 __INT_FAST32_FMTd__
#define SCNiFAST32 __INT_FAST32_FMTi__
#define SCNoFAST32 __UINT_FAST32_FMTo__
#define SCNuFAST32 __UINT_FAST32_FMTu__
#define SCNxFAST32 __UINT_FAST32_FMTx__
#define SCNdFAST64 __INT_FAST64_FMTd__
#define SCNiFAST64 __INT_FAST64_FMTi__
#define SCNoFAST64 __UINT_FAST64_FMTo__
#define SCNuFAST64 __UINT_FAST64_FMTu__
#define SCNxFAST64 __UINT_FAST64_FMTx__
#define SCNdLEAST8  __INT_LEAST8_FMTd__
#define SCNiLEAST8  __INT_LEAST8_FMTi__
#define SCNoLEAST8  __UINT_LEAST8_FMTo__
#define SCNuLEAST8  __UINT_LEAST8_FMTu__
#define SCNxLEAST8  __UINT_LEAST8_FMTx__
#define SCNdLEAST16 __INT_LEAST16_FMTd__
#define SCNiLEAST16 __INT_LEAST16_FMTi__
#define SCNoLEAST16 __UINT_LEAST16_FMTo__
#define SCNuLEAST16 __UINT_LEAST16_FMTu__
#define SCNxLEAST16 __UINT_LEAST16_FMTx__
#define SCNdLEAST32 __INT_LEAST32_FMTd__
#define SCNiLEAST32 __INT_LEAST32_FMTi__
#define SCNoLEAST32 __UINT_LEAST32_FMTo__
#define SCNuLEAST32 __UINT_LEAST32_FMTu__
#define SCNxLEAST32 __UINT_LEAST32_FMTx__
#define SCNdLEAST64 __INT_LEAST64_FMTd__
#define SCNiLEAST64 __INT_LEAST64_FMTi__
#define SCNoLEAST64 __UINT_LEAST64_FMTo__
#define SCNuLEAST64 __UINT_LEAST64_FMTu__
#define SCNxLEAST64 __UINT_LEAST64_FMTx__
#define SCNdMAX __INTMAX_FMTd__
#define SCNiMAX __INTMAX_FMTi__
#define SCNoMAX __UINTMAX_FMTo__
#define SCNuMAX __UINTMAX_FMTu__
#define SCNxMAX __UINTMAX_FMTx__
#define SCNdPTR __INTPTR_FMTd__
#define SCNiPTR __INTPTR_FMTi__
#define SCNoPTR __UINTPTR_FMTo__
#define SCNuPTR __UINTPTR_FMTu__
#define SCNxPTR __UINTPTR_FMTx__

#else /* GCC family: derive from ABI decisions */

/* Default arguments promote int8/16 to int, so plain "d"/"u"/"x" is exact. */
#define PRId8 "d"
#define PRIi8 "i"
#define PRIo8 "o"
#define PRIu8 "u"
#define PRIx8 "x"
#define PRIX8 "X"
#define PRId16 "d"
#define PRIi16 "i"
#define PRIo16 "o"
#define PRIu16 "u"
#define PRIx16 "x"
#define PRIX16 "X"

#if defined(__arm__) && !defined(__linux__)
/* arm-none-eabi GCC maps int32_t/int_least32_t to long, fast8/fast16 to int. */
#define __EVO_SCNFAST8 ""
#define __EVO_PRI32 "l"
#define __EVO_PRILEAST32 "l"
#define __EVO_PRIFAST32 ""
#define __EVO_PRIFAST16 ""
#elif defined(__SIZEOF_LONG__) && (__SIZEOF_LONG__ == 8)
#define __EVO_SCNFAST8 "hh"
#define __EVO_PRI32 ""
#define __EVO_PRILEAST32 ""
#define __EVO_PRIFAST32 "l"
#define __EVO_PRIFAST16 "l"
#else
#define __EVO_SCNFAST8 "hh"
#define __EVO_PRI32 ""
#define __EVO_PRILEAST32 ""
#define __EVO_PRIFAST32 ""
#define __EVO_PRIFAST16 ""
#endif

#if defined(__SIZEOF_LONG__) && (__SIZEOF_LONG__ == 8)
#define __EVO_PRI64 "l"
#else
#define __EVO_PRI64 "ll"
#endif
#if defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 8)
#define __EVO_PRIPTR "l"
#else
#define __EVO_PRIPTR ""
#endif

#define PRId32 __EVO_PRI32 "d"
#define PRIi32 __EVO_PRI32 "i"
#define PRIo32 __EVO_PRI32 "o"
#define PRIu32 __EVO_PRI32 "u"
#define PRIx32 __EVO_PRI32 "x"
#define PRIX32 __EVO_PRI32 "X"
#define PRId64 __EVO_PRI64 "d"
#define PRIi64 __EVO_PRI64 "i"
#define PRIo64 __EVO_PRI64 "o"
#define PRIu64 __EVO_PRI64 "u"
#define PRIx64 __EVO_PRI64 "x"
#define PRIX64 __EVO_PRI64 "X"
#define PRIdFAST8  "d"
#define PRIiFAST8  "i"
#define PRIoFAST8  "o"
#define PRIuFAST8  "u"
#define PRIxFAST8  "x"
#define PRIXFAST8  "X"
#define PRIdFAST16 __EVO_PRIFAST16 "d"
#define PRIiFAST16 __EVO_PRIFAST16 "i"
#define PRIoFAST16 __EVO_PRIFAST16 "o"
#define PRIuFAST16 __EVO_PRIFAST16 "u"
#define PRIxFAST16 __EVO_PRIFAST16 "x"
#define PRIXFAST16 __EVO_PRIFAST16 "X"
#define PRIdFAST32 __EVO_PRIFAST32 "d"
#define PRIiFAST32 __EVO_PRIFAST32 "i"
#define PRIoFAST32 __EVO_PRIFAST32 "o"
#define PRIuFAST32 __EVO_PRIFAST32 "u"
#define PRIxFAST32 __EVO_PRIFAST32 "x"
#define PRIXFAST32 __EVO_PRIFAST32 "X"
#define PRIdFAST64 __EVO_PRI64 "d"
#define PRIiFAST64 __EVO_PRI64 "i"
#define PRIoFAST64 __EVO_PRI64 "o"
#define PRIuFAST64 __EVO_PRI64 "u"
#define PRIxFAST64 __EVO_PRI64 "x"
#define PRIXFAST64 __EVO_PRI64 "X"
#define PRIdLEAST8  "d"
#define PRIiLEAST8  "i"
#define PRIoLEAST8  "o"
#define PRIuLEAST8  "u"
#define PRIxLEAST8  "x"
#define PRIXLEAST8  "X"
#define PRIdLEAST16 "d"
#define PRIiLEAST16 "i"
#define PRIoLEAST16 "o"
#define PRIuLEAST16 "u"
#define PRIxLEAST16 "x"
#define PRIXLEAST16 "X"
#define PRIdLEAST32 __EVO_PRILEAST32 "d"
#define PRIiLEAST32 __EVO_PRILEAST32 "i"
#define PRIoLEAST32 __EVO_PRILEAST32 "o"
#define PRIuLEAST32 __EVO_PRILEAST32 "u"
#define PRIxLEAST32 __EVO_PRILEAST32 "x"
#define PRIXLEAST32 __EVO_PRILEAST32 "X"
#define PRIdLEAST64 __EVO_PRI64 "d"
#define PRIiLEAST64 __EVO_PRI64 "i"
#define PRIoLEAST64 __EVO_PRI64 "o"
#define PRIuLEAST64 __EVO_PRI64 "u"
#define PRIxLEAST64 __EVO_PRI64 "x"
#define PRIXLEAST64 __EVO_PRI64 "X"
#define PRIdMAX __EVO_PRI64 "d"
#define PRIiMAX __EVO_PRI64 "i"
#define PRIoMAX __EVO_PRI64 "o"
#define PRIuMAX __EVO_PRI64 "u"
#define PRIxMAX __EVO_PRI64 "x"
#define PRIXMAX __EVO_PRI64 "X"
#define PRIdPTR __EVO_PRIPTR "d"
#define PRIiPTR __EVO_PRIPTR "i"
#define PRIoPTR __EVO_PRIPTR "o"
#define PRIuPTR __EVO_PRIPTR "u"
#define PRIxPTR __EVO_PRIPTR "x"
#define PRIXPTR __EVO_PRIPTR "X"
#define SCNd8  "hhd"
#define SCNi8  "hhi"
#define SCNo8  "hho"
#define SCNu8  "hhu"
#define SCNx8  "hhx"
#define SCNd16 "hd"
#define SCNi16 "hi"
#define SCNo16 "ho"
#define SCNu16 "hu"
#define SCNx16 "hx"
#define SCNd32 __EVO_PRI32 "d"
#define SCNi32 __EVO_PRI32 "i"
#define SCNo32 __EVO_PRI32 "o"
#define SCNu32 __EVO_PRI32 "u"
#define SCNx32 __EVO_PRI32 "x"
#define SCNd64 __EVO_PRI64 "d"
#define SCNi64 __EVO_PRI64 "i"
#define SCNo64 __EVO_PRI64 "o"
#define SCNu64 __EVO_PRI64 "u"
#define SCNx64 __EVO_PRI64 "x"
#define SCNdFAST8  __EVO_SCNFAST8 "d"
#define SCNiFAST8  __EVO_SCNFAST8 "i"
#define SCNoFAST8  __EVO_SCNFAST8 "o"
#define SCNuFAST8  __EVO_SCNFAST8 "u"
#define SCNxFAST8  __EVO_SCNFAST8 "x"
#define SCNdFAST16 __EVO_PRIFAST16 "d"
#define SCNiFAST16 __EVO_PRIFAST16 "i"
#define SCNoFAST16 __EVO_PRIFAST16 "o"
#define SCNuFAST16 __EVO_PRIFAST16 "u"
#define SCNxFAST16 __EVO_PRIFAST16 "x"
#define SCNdFAST32 __EVO_PRIFAST32 "d"
#define SCNiFAST32 __EVO_PRIFAST32 "i"
#define SCNoFAST32 __EVO_PRIFAST32 "o"
#define SCNuFAST32 __EVO_PRIFAST32 "u"
#define SCNxFAST32 __EVO_PRIFAST32 "x"
#define SCNdFAST64 __EVO_PRI64 "d"
#define SCNiFAST64 __EVO_PRI64 "i"
#define SCNoFAST64 __EVO_PRI64 "o"
#define SCNuFAST64 __EVO_PRI64 "u"
#define SCNxFAST64 __EVO_PRI64 "x"
#define SCNdLEAST8  "hhd"
#define SCNiLEAST8  "hhi"
#define SCNoLEAST8  "hho"
#define SCNuLEAST8  "hhu"
#define SCNxLEAST8  "hhx"
#define SCNdLEAST16 "hd"
#define SCNiLEAST16 "hi"
#define SCNoLEAST16 "ho"
#define SCNuLEAST16 "hu"
#define SCNxLEAST16 "hx"
#define SCNdLEAST32 __EVO_PRILEAST32 "d"
#define SCNiLEAST32 __EVO_PRILEAST32 "i"
#define SCNoLEAST32 __EVO_PRILEAST32 "o"
#define SCNuLEAST32 __EVO_PRILEAST32 "u"
#define SCNxLEAST32 __EVO_PRILEAST32 "x"
#define SCNdLEAST64 __EVO_PRI64 "d"
#define SCNiLEAST64 __EVO_PRI64 "i"
#define SCNoLEAST64 __EVO_PRI64 "o"
#define SCNuLEAST64 __EVO_PRI64 "u"
#define SCNxLEAST64 __EVO_PRI64 "x"
#define SCNdMAX __EVO_PRI64 "d"
#define SCNiMAX __EVO_PRI64 "i"
#define SCNoMAX __EVO_PRI64 "o"
#define SCNuMAX __EVO_PRI64 "u"
#define SCNxMAX __EVO_PRI64 "x"
#define SCNdPTR __EVO_PRIPTR "d"
#define SCNiPTR __EVO_PRIPTR "i"
#define SCNoPTR __EVO_PRIPTR "o"
#define SCNuPTR __EVO_PRIPTR "u"
#define SCNxPTR __EVO_PRIPTR "x"

#endif

#endif
