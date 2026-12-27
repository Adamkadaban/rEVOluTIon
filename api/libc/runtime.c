/* Constructors, exit handling and access to the values saved by crt0.S. */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"

AppAPI *evo_api(void)       { return __evo_crt_state.api; }
void *evo_base(void)        { return __evo_crt_state.base; }
void *evo_heap_low(void)    { return __evo_crt_state.heap_low; }
void *evo_heap_high(void)   { return __evo_crt_state.heap_high; }

typedef void (*init_fn)(void);

extern const init_fn __init_array_start[], __init_array_end[];
extern const init_fn __fini_array_start[], __fini_array_end[];

void __evo_run_init(void)
{
    for (const init_fn *f = __init_array_start; f != __init_array_end; f++) (*f)();
}

struct exit_handler { void (*fn)(void *); void *arg; };

#define INITIAL_HANDLERS 32

struct handler_list {
    struct exit_handler *items;
    struct exit_handler *initial;
    unsigned count;
    unsigned capacity;
};

static struct exit_handler normal_initial[INITIAL_HANDLERS];
static struct exit_handler quick_initial[INITIAL_HANDLERS];
static struct handler_list normal_handlers = {
    normal_initial, normal_initial, 0, INITIAL_HANDLERS
};
static struct handler_list quick_handlers = {
    quick_initial, quick_initial, 0, INITIAL_HANDLERS
};
static unsigned fini_done;
void (*__evo_store_files)(void);
void (*__evo_show_screen)(void);

static int add_handler(struct handler_list *list, void (*fn)(void *), void *arg)
{
    if (!fn) return -1;
    if (list->count == list->capacity) {
        unsigned next_capacity = list->capacity * 2u;
        if (next_capacity <= list->capacity ||
            next_capacity > SIZE_MAX / sizeof *list->items)
            return -1;
        struct exit_handler *next;
        if (list->items == list->initial) {
            next = malloc((size_t)next_capacity * sizeof *next);
            if (next)
                memcpy(next, list->items, (size_t)list->count * sizeof *next);
        } else {
            next = realloc(list->items, (size_t)next_capacity * sizeof *next);
        }
        if (!next) return -1;
        list->items = next;
        list->capacity = next_capacity;
    }
    list->items[list->count].fn = fn;
    list->items[list->count++].arg = arg;
    return 0;
}

/* C++ static destructors arrive here with their object as arg. */
int __cxa_atexit(void (*fn)(void *), void *arg, void *dso);
int __cxa_atexit(void (*fn)(void *), void *arg, void *dso)
{
    (void)dso;
    return add_handler(&normal_handlers, fn, arg);
}

static void call_plain(void *fn)
{
    ((init_fn)(uintptr_t)fn)();
}

int atexit(void (*fn)(void))
{
    return add_handler(&normal_handlers, call_plain, (void *)(uintptr_t)fn);
}

int at_quick_exit(void (*fn)(void))
{
    return add_handler(&quick_handlers, call_plain, (void *)(uintptr_t)fn);
}

/* Each entry is consumed before it runs, so a handler that calls exit()
 * continues with the remaining ones instead of repeating itself. */
void exit(int status)
{
    size_t fini_count = (size_t)(__fini_array_end - __fini_array_start);

    while (normal_handlers.count) {
        normal_handlers.count--;
        normal_handlers.items[normal_handlers.count].fn(
            normal_handlers.items[normal_handlers.count].arg);
    }
    while (fini_done < fini_count)
        __fini_array_start[fini_count - ++fini_done]();
    if (__evo_store_files) __evo_store_files();
    _Exit(status);
}

void quick_exit(int status)
{
    while (quick_handlers.count) {
        quick_handlers.count--;
        quick_handlers.items[quick_handlers.count].fn(
            quick_handlers.items[quick_handlers.count].arg);
    }
    _Exit(status);
}

void abort(void)
{
    _Exit(134);
}

void __evo_fatal(const char *message)
{
    evo_console_write("\n", 1);
    evo_console_write(message, strlen(message));
    evo_console_write("\n", 1);
    evo_console_present();
    evo_api()->wait_key();
    abort();
}

void __evo_assert_fail(const char *expr, const char *file, unsigned line)
{
    char digits[11], *p = digits + sizeof digits;
    size_t len;

    do *--p = (char)('0' + line % 10u); while (line /= 10u);
    len = (size_t)(digits + sizeof digits - p);

    evo_console_write("\nAssertion failed: ", 19);
    evo_console_write(expr, strlen(expr));
    evo_console_write("\n", 1);
    evo_console_write(file, strlen(file));
    evo_console_write(":", 1);
    evo_console_write(p, len);
    evo_console_write("\n", 1);
    evo_console_present();
    /* The launcher repaints as soon as the app returns. */
    evo_api()->wait_key();
    abort();
}
