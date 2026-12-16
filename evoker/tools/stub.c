#include "evo_api.h"
#include "evo_lib.h"

EVO_ENTRY {
    fb_fill(api, 0, 0, 320, 240, C_BLUE);
    api->draw_text_center(160, 96, "APP PLACEHOLDER", C_WHITE, 2);
    api->draw_text_center(160, 124, "CLEAR TO RETURN", C_ICE, 1);
    while ((api->present(), api->wait_key()) != K_CLEAR) { }
    return 0;
}
