#include "evo_api.h"
#include "evo_lib.h"

EVO_ENTRY {
    api->clear(C_CREAM);
    api->draw_text_center(160, 100, "Hello, Evo!", C_BLUE, 2);
    api->present();
    api->wait_key();
    return 0;
}
