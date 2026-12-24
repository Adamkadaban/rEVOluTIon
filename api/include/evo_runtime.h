#ifndef EVO_RUNTIME_H
#define EVO_RUNTIME_H

/* Runtime services for apps started by crt0.S (`int main(void)`). */

#include <stddef.h>
#include "../evo_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/* API table for this launch. Valid from the first constructor to exit. */
AppAPI *evo_api(void);
/* Address at which the app image was loaded. */
void *evo_base(void);

/* Heap region given by the loader: [evo_heap_low(), evo_heap_high()). It
 * belongs to malloc(); do not write to it directly if the app uses malloc. */
void *evo_heap_low(void);
void *evo_heap_high(void);
/* Total free payload bytes, and the largest single malloc() that can succeed. */
size_t evo_heap_free(void);
size_t evo_heap_largest_free(void);

/* Text console used by printf(), puts() and putchar().
 *
 * A grid of 8x10-pixel cells over the whole screen, black on white by default.
 * Output goes to api->fb. '\n' starts a new line, '\r' returns to column 0,
 * '\t' moves to the next multiple of 8, '\b' moves back one cell and '\f'
 * clears. Text wraps at the right edge and scrolls the screen at the bottom.
 *
 * Nothing is cleared at startup; call evo_console_clear() for a blank screen.
 * With auto-present on (the default), each output call presents the rows it
 * changed. Turn it off when drawing whole frames with api->present(). */
#define EVO_CONSOLE_CELL_W 8
#define EVO_CONSOLE_CELL_H 10
#define EVO_CONSOLE_COLS   40
#define EVO_CONSOLE_ROWS   24

void evo_console_clear(void);
/* Move the cursor; out-of-range values are clamped to the grid. */
void evo_console_at(int col, int row);
void evo_console_color(u16 fg, u16 bg);
void evo_console_autopresent(int enabled);
void evo_console_write(const char *s, size_t len);
/* Present pending rows now, whatever the auto-present setting. */
void evo_console_present(void);

/* Formatted text at a pixel position, drawn with api->draw_text. Does not use
 * the console cursor and does not present. Output is cut to 127 characters. */
void evo_printf_at(int x, int y, u16 color, int scale, const char *fmt, ...)
    __attribute__((format(printf, 5, 6)));

#ifdef __cplusplus
}
#endif

#endif
