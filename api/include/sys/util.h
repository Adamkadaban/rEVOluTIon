#ifndef EVO_SYS_UTIL_H
#define EVO_SYS_UTIL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Between min and max, including both. */
#define randInt(min, max) ((unsigned)random() % ((max) - (min) + 1) + (min))
uint32_t random(void);
void srandom(uint32_t seed);

/* Loads are atomic on the Evo. */
static inline uint32_t atomic_load_32(volatile uint32_t *p) { return *p; }
static inline uint32_t atomic_load_increasing_32(volatile uint32_t *p) { return *p; }
static inline uint32_t atomic_load_decreasing_32(volatile uint32_t *p) { return *p; }

#ifdef __cplusplus
}
#endif

#endif
