/* First-fit allocator over the loader's heap region.
 *
 * Every block starts with a two-word header. Free blocks form a list sorted by
 * address, so free() can merge a block with both neighbours. Live blocks hold
 * a tag in place of the list link, which catches most invalid frees. */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"

typedef struct block {
    size_t size;                /* whole block, header included */
    struct block *next;         /* free: list link; live: LIVE_TAG */
} block_t;

#define ALIGN     ((size_t)8)
#define HEADER    sizeof(block_t)
#define MIN_BLOCK (HEADER + ALIGN)
#define LIVE_TAG  ((block_t *)(uintptr_t)0xA110C8EDu)   /* never aligned */

_Static_assert(sizeof(block_t) % 8 == 0, "payload must stay 8-byte aligned");

static block_t *free_list;
static int ready;

static void heap_init(void)
{
    uintptr_t lo = ((uintptr_t)__evo_crt_state.heap_low + ALIGN - 1) & ~(uintptr_t)(ALIGN - 1);
    uintptr_t hi = (uintptr_t)__evo_crt_state.heap_high & ~(uintptr_t)(ALIGN - 1);

    ready = 1;
    if (hi > lo && hi - lo >= MIN_BLOCK) {
        free_list = (block_t *)lo;
        free_list->size = hi - lo;
        free_list->next = NULL;
    }
}

static block_t *block_after(block_t *b)
{
    return (block_t *)(void *)((unsigned char *)b + b->size);
}

/* Block size for a request, or 0 if it cannot be represented. */
static size_t block_size(size_t payload)
{
    if (payload > (size_t)PTRDIFF_MAX - HEADER - ALIGN) return 0;
    if (payload < ALIGN) payload = ALIGN;
    return (payload + HEADER + ALIGN - 1) & ~(ALIGN - 1);
}

static block_t *live_block(void *p)
{
    block_t *b = (block_t *)(void *)((unsigned char *)p - HEADER);
    if (((uintptr_t)p & (ALIGN - 1)) || b->next != LIVE_TAG) abort();
    return b;
}

/* Cut b down to need bytes if the remainder can stand alone. */
static block_t *split(block_t *b, size_t need)
{
    block_t *rest;
    if (b->size - need < MIN_BLOCK) return NULL;
    rest = (block_t *)(void *)((unsigned char *)b + need);
    rest->size = b->size - need;
    b->size = need;
    return rest;
}

static void insert_free(block_t *b)
{
    block_t *prev = NULL, *next = free_list;

    while (next && next < b) {
        prev = next;
        next = next->next;
    }
    b->next = next;
    if (next && block_after(b) == next) {
        b->size += next->size;
        b->next = next->next;
        next->next = NULL;
    }
    if (prev && block_after(prev) == b) {
        prev->size += b->size;
        prev->next = b->next;
        b->next = NULL;         /* a stale header must not look live */
    } else if (prev) {
        prev->next = b;
    } else {
        free_list = b;
    }
}

void *malloc(size_t size)
{
    size_t need = block_size(size);
    block_t **link, *b, *rest;

    if (!ready) heap_init();
    for (link = &free_list; need && (b = *link) != NULL; link = &b->next) {
        if (b->size < need) continue;
        rest = split(b, need);
        if (rest) {
            rest->next = b->next;
            *link = rest;
        } else {
            *link = b->next;
        }
        b->next = LIVE_TAG;
        return b + 1;
    }
    errno = ENOMEM;
    return NULL;
}

void free(void *p)
{
    if (p) insert_free(live_block(p));
}

void *calloc(size_t count, size_t size)
{
    size_t total;
    void *p;
    if (__builtin_mul_overflow(count, size, &total)) {
        errno = ENOMEM;
        return NULL;
    }
    p = malloc(total);
    if (p) memset(p, 0, total);
    return p;
}

void *realloc(void *p, size_t size)
{
    block_t *b, *rest, *next, **link;
    size_t need;
    void *q;

    if (!p) return malloc(size);
    b = live_block(p);
    if (!size) {
        free(p);
        return NULL;
    }
    need = block_size(size);
    if (!need) {
        errno = ENOMEM;
        return NULL;
    }

    if (b->size < need) {
        /* Take over the following block if it is free and large enough. */
        next = block_after(b);
        for (link = &free_list; *link && *link < next; link = &(*link)->next) { }
        if (*link == next && next && b->size + next->size >= need) {
            *link = next->next;
            next->next = NULL;
            b->size += next->size;
        }
    }
    if (b->size >= need) {
        rest = split(b, need);
        if (rest) insert_free(rest);
        return p;
    }

    q = malloc(size);
    if (q) {
        memcpy(q, p, b->size - HEADER);
        free(p);
    }
    return q;
}

size_t evo_heap_free(void)
{
    size_t total = 0;
    if (!ready) heap_init();
    for (block_t *b = free_list; b; b = b->next) total += b->size - HEADER;
    return total;
}

size_t evo_heap_largest_free(void)
{
    size_t best = 0;
    if (!ready) heap_init();
    for (block_t *b = free_list; b; b = b->next)
        if (b->size - HEADER > best) best = b->size - HEADER;
    return best;
}
