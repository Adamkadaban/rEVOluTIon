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
