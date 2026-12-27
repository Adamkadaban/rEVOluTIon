/* ZX7 decoder compatible with Einar Saukas' standard ZX7 bitstream. */
#include <compression.h>

struct zx7_in {
    const uint8_t *src;
    size_t len, pos;
    uint8_t bits, mask;
    int error;
};

static uint8_t get_byte(struct zx7_in *in)
{
    if (in->pos >= in->len) { in->error = 1; return 0; }
    return in->src[in->pos++];
}

static int get_bit(struct zx7_in *in)
{
    if (!in->mask) {
        if (in->pos >= in->len) { in->error = 1; return 0; }
        in->bits = in->src[in->pos++];
        in->mask = 0x80;
    }
    int v = (in->bits & in->mask) != 0;
    in->mask >>= 1;
    return v;
}

static unsigned read_gamma(struct zx7_in *in, int *end)
{
    unsigned zeros = 0;
    while (!get_bit(in)) {
        if (in->error) { *end = 0; return 0; }
        if (++zeros > 15) { *end = 1; return 0; }
    }
    if (in->error) return 0;
    unsigned value = 1;
    while (zeros--) value = (value << 1) | (unsigned)get_bit(in);
    return value;
}

int evo_zx7_decompress(uint8_t *dst, size_t dst_cap,
                       const uint8_t *src, size_t src_len, size_t *out_len)
{
    if (!dst || !src || !src_len) return -1;
    struct zx7_in in = { src, src_len, 0, 0, 0, 0 };
    struct { size_t pos; } st = { 0 };

    if (dst_cap == 0) return -1;
    dst[st.pos++] = get_byte(&in);
    if (in.error) return -1;

    for (;;) {
        if (!get_bit(&in)) {
            if (in.error) return -1;
            uint8_t v = get_byte(&in);
            if (in.error || st.pos >= dst_cap) return -1;
            dst[st.pos++] = v;
        } else {
            if (in.error) return -1;
            int end = 0;
            unsigned len = read_gamma(&in, &end);
            if (end) {
                if (out_len) *out_len = st.pos;
                return 0;
            }
            if (in.error || len == 0) return -1;
            len += 1; /* stored gamma is length - 1; minimum match is 2 */
            uint8_t lo = get_byte(&in);
            if (in.error) return -1;
            unsigned off;
            if (lo < 128) {
                off = lo;
            } else {
                unsigned hi = 0;
                for (int i = 0; i < 4; i++) hi = (hi << 1) | (unsigned)get_bit(&in);
                if (in.error) return -1;
                off = (lo & 127u) | (hi << 7);
                off += 128;
            }
            off += 1;
            if (off > st.pos || len > dst_cap - st.pos) return -1;
            for (unsigned i = 0; i < len; i++) {
                dst[st.pos] = dst[st.pos - off];
                st.pos++;
            }
        }
    }
}

void zx7_Decompress(void *dst, const void *src)
{
    (void)evo_zx7_decompress((uint8_t *)dst, (size_t)-1,
                             (const uint8_t *)src, (size_t)-1, NULL);
}

/* Matches can overlap what they write. */
static uint8_t *copy_back(uint8_t *to, size_t offset, size_t length)
{
    for (; length--; to++) *to = to[-(ptrdiff_t)offset];
    return to;
}

struct zx0 { const uint8_t *in; unsigned mask, bits; int reuse; };

static unsigned zx0_bit(struct zx0 *z)
{
    if (z->reuse) {                 /* the low bit of the last offset byte */
        z->reuse = 0;
        return z->in[-1] & 1u;
    }
    z->mask >>= 1;
    if (!z->mask) {
        z->mask = 128;
        z->bits = *z->in++;
    }
    return (z->bits & z->mask) != 0;
}

/* Interlaced Elias gamma code. */
static size_t zx0_number(struct zx0 *z, unsigned invert)
{
    size_t v = 1;
    while (!zx0_bit(z)) v = v << 1 | (zx0_bit(z) ^ invert);
    return v;
}

void zx0_Decompress(void *dst, const void *src)
{
    struct zx0 z = { src, 0, 0, 0 };
    uint8_t *out = dst;
    size_t offset = 1;
    for (;;) {
        for (size_t n = zx0_number(&z, 0); n--;) *out++ = *z.in++;
        if (!zx0_bit(&z)) {
            out = copy_back(out, offset, zx0_number(&z, 0));
            if (!zx0_bit(&z)) continue;
        }
        do {
            size_t high = zx0_number(&z, 1);
            if (high == 256) return;
            offset = high * 128 - (*z.in++ >> 1);
            z.reuse = 1;
            out = copy_back(out, offset, zx0_number(&z, 0) + 1);
        } while (zx0_bit(&z));
    }
}

static size_t lz4_length(const uint8_t **in, size_t length)
{
    unsigned more = length == 15 ? 255 : 0;
    while (more == 255) length += more = *(*in)++;
    return length;
}

size_t lz4_Decompress_Block(void *dst, const void *src, size_t size)
{
    const uint8_t *in = src, *end = in + size;
    uint8_t *out = dst;
    while (in < end) {
        unsigned token = *in++;
        for (size_t n = lz4_length(&in, token >> 4); n--;) *out++ = *in++;
        if (in >= end) break;       /* the last sequence has no match */
        size_t offset = in[0] | (size_t)in[1] << 8;
        in += 2;
        out = copy_back(out, offset, lz4_length(&in, token & 15) + 4);
    }
    return (size_t)(out - (uint8_t *)dst);
}

void lz4_Decompress(void *dst, const void *src)
{
    const uint8_t *in = src;
    lz4_Decompress_Block(dst, in + 3, in[0] | (size_t)in[1] << 8 | (size_t)in[2] << 16);
}
