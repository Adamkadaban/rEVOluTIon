/* Self test for the app loader: code and constants run from the archive,
 * and data, BSS, heap and stack use the calculator's free RAM. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "evo_runtime.h"

/* Too big for RAM on many calculators. It stays in the archive. */
static const unsigned char bulk[100000] = {[0] = 1, [50000] = 2, [99999] = 3};

static int twice(int x) { return x * 2; }
static int square(int x) { return x * x; }

/* Constants holding addresses are relocated in RAM on each launch. */
static const struct { const char *name; int (*fn)(int); } table[] = {
    {"twice", twice}, {"square", square},
};
static int counter = 41;
static int *counter_pointer = &counter;

/* Uses more stack than a normal app has. */
__attribute__((noinline)) static unsigned deep(unsigned n)
{
    volatile unsigned char pad[200];
    memset((void *)pad, (int)n, sizeof(pad));
    return n ? deep(n - 1) + pad[n % sizeof(pad)] : 0;
}

static int failures;

static void check(const char *what, int ok)
{
    printf("%-26s %s\n", what, ok ? "ok" : "FAILED");
    failures += !ok;
}

int main(void)
{
    AppAPI *api = evo_api();
    unsigned expect = 0, size;

    evo_console_clear();
    printf("Text at %p, RAM at %p\n", (void *)bulk, evo_base());
    printf("Free heap: %u bytes\n\n", (unsigned)evo_heap_free());

    check("constants in flash", bulk[0] + bulk[50000] + bulk[99999] == 6 &&
                                (unsigned)bulk < 0x1000000u);
    check("pointer tables", !strcmp(table[1].name, "square") &&
                            table[0].fn(5) == 10 && table[1].fn(5) == 25);
    ++*counter_pointer;
    check("initialized data", counter == 42);
    for (unsigned i = 1; i <= 60; i++) expect += i;
    check("deep stack", deep(60) == expect);

    unsigned char *block = malloc(200000);
    if (block) memset(block, 0x5A, 200000);
    check("200 KB allocation", block && block[199999] == 0x5A);

    int written = block ? api->file_write("LGTEST", block, 30001) : -1;
    const unsigned char *file = api->file_find("LGTEST", &size);
    if (written == -2) {
        printf("No clean space for a 30 KB file.\nEVOKER makes room after this app.\n");
    } else {
        check("write archive file", written == 0);
        check("read it in place", file && size == 30001 && !memcmp(file, block, size));
    }
    check("replace it", api->file_write("lgtest", "second", 7) == 0 &&
                        (file = api->file_find("LGTEST", &size)) && size == 7 &&
                        !strcmp((const char *)file, "second"));
    check("delete it", api->file_delete("LGTEST") == 0 && !api->file_find("LGTEST", &size));
    free(block);

    printf("\n%s. Press a key.", failures ? "Some checks failed" : "All checks passed");
    api->wait_key();
    return 0;
}
