/* EVOKER SDK starter template.
 * Build: api/build_app.sh apps/<name>/<name>.c build/<name>.bin
 * Return from app_main() on K_CLEAR; call api->present() after drawing.
 * No libc, malloc, float, 64-bit division, or retained api/fb pointers.
 */
#include "evo_api.h"
#include "evo_lib.h"

#define APP_TITLE    "MY APP"
#define APP_SUBTITLE "Short description"

EVO_ENTRY {
    int counter = 0;
    int selected = 0;

    for (;;) {
        api->clear(C_CREAM);
        draw_app_header(api, APP_TITLE, C_BLUE);
        api->draw_text_center(160, 38, APP_SUBTITLE, C_DGRAY, 1);

        api->draw_text_center(160, 82, "COUNTER", C_BLUE, 2);
        draw_int_center(api, 160, 102, counter, C_DARK, 4);

        if (selected == 0) api->fill_round(52, 142, 100, 28, C_BLUE);
        else api->fill_round(52, 142, 100, 28, C_WHITE);
        api->draw_text_center(102, 151, "ADD 1", selected == 0 ? C_WHITE : C_DARK, 1);

        if (selected == 1) api->fill_round(168, 142, 100, 28, C_BLUE);
        else api->fill_round(168, 142, 100, 28, C_WHITE);
        api->draw_text_center(218, 151, "RESET", selected == 1 ? C_WHITE : C_DARK, 1);

        draw_app_footer(api, "LEFT/RIGHT MOVE   ENTER SELECT   CLEAR EXIT");
        api->present();

        u16 k = api->wait_key();
        if (k == K_CLEAR) break;
        if (k == K_LEFT) selected = 0;
        else if (k == K_RIGHT) selected = 1;
        else if (k == K_ENTER) {
            if (selected == 1) counter = 0;
            else if (counter < 9999) counter++;
        }
    }
    return 0;
}
