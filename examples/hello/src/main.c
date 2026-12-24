#include <stdio.h>
#include "evo_runtime.h"

int main(void) {
    printf("Hello, Evo!\n");
    evo_api()->present();
    evo_api()->wait_key();
    return 0;
}
