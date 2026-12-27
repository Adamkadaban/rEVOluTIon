/* ZX7, ZX0 (both by Einar Saukas) and LZ4 decompression. */
#ifndef EVO_COMPRESSION_H
#define EVO_COMPRESSION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Decode a standard ZX7 stream into dst (capacity dst_cap). Returns 0 on
 * success and sets *out_len when nonnull; returns -1 on malformed/truncated
 * input or output overflow. */
int evo_zx7_decompress(uint8_t *dst, size_t dst_cap,
                       const uint8_t *src, size_t src_len, size_t *out_len);

/* CE-compatible unbounded entry points. The compressed asset must be trusted
 * and its decoded size known; prefer evo_zx7_decompress for new code. */
void zx7_Decompress(void *dst, const void *src);
void zx0_Decompress(void *dst, const void *src);
/* The source starts with its compressed size in 3 bytes, low byte first. */
void lz4_Decompress(void *dst, const void *src);
/* A bare LZ4 block. Returns the decompressed size. */
size_t lz4_Decompress_Block(void *dst, const void *src, size_t size);

#ifdef __cplusplus
}
#endif

#endif
