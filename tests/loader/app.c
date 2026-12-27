/* Test app: checks what the loader promises and reports through the app table. */
#include "../../api/evo_lib.h"

int counter = 41;
int *pointer = &counter;
int zeroed[300];
static int twice(int x) { return 2 * x; }
int (*const functions[])(int) = {twice};
const char *const words[] = {"in", "place"};

typedef struct { u32 text, ram, stack, low, high, bad; int (*hook)(int); } Report;

__attribute__((section(".text.entry"), used))
int app_main(AppAPI *api, void *ram, void *low, void *high)
{
    Report *report = (Report *)api->uninstall;
    int local = 0, bad = 0;
    report->text = (u32)words[1];
    report->ram = (u32)&counter;
    report->stack = (u32)&local;
    report->low = (u32)low;
    report->high = (u32)high;
    if (*pointer != 41 || functions[0](4) != 8 || words[1][0] != 'p') bad |= 1;
    for (int i = 0; i < 300; i++) if (zeroed[i]) bad |= 2;
    if ((u32)ram > (u32)&counter || (u32)&zeroed[300] > (u32)low) bad |= 4;
    u32 sp;
    __asm__("mov %0, sp" : "=r"(sp));
    if (sp & 7) bad |= 8;
    counter++;
    report->bad = (u32)bad;
    return report->hook ? report->hook(7) : 0x1234;
}
