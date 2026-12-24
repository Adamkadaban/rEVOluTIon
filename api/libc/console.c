#include <stdio.h>
#include <string.h>
#include "internal.h"
#include "../evo_lib.h"

#define CELL_W EVO_CONSOLE_CELL_W
#define CELL_H EVO_CONSOLE_CELL_H
#define COLS   EVO_CONSOLE_COLS
#define ROWS   EVO_CONSOLE_ROWS

/* The cursor may rest at col == COLS or row == ROWS. Wrapping and scrolling
 * wait for the next character, so a full line followed by '\n' does not skip a
 * line and a final '\n' does not leave the bottom row empty. */
static int col, row;
static u16 fg = C_BLACK, bg = C_WHITE;
static unsigned char manual_present;
static unsigned char dirty_first, dirty_end;    /* text rows; empty if equal */

static void mark_dirty(int first, int end)
{
    if (dirty_first == dirty_end) {
        dirty_first = (unsigned char)first;
        dirty_end = (unsigned char)end;
        return;
    }
    if (first < dirty_first) dirty_first = (unsigned char)first;
    if (end > dirty_end) dirty_end = (unsigned char)end;
}

void evo_console_present(void)
{
    if (dirty_first == dirty_end) return;
    evo_present_rows(evo_api(), dirty_first * (u32)CELL_H,
                     (u32)(dirty_end - dirty_first) * CELL_H);
    dirty_first = dirty_end = 0;
}

void __evo_console_end(void)
{
    if (!manual_present) evo_console_present();
}

static void clear_screen(void)
{
    evo_api()->clear(bg);
    col = row = 0;
    mark_dirty(0, ROWS);
}

static void scroll_if_needed(void)
{
    AppAPI *api = evo_api();
    volatile u16 *fb = api->fb;

    if (row < ROWS) return;
    /* Halfword accesses: fb may be the display surface itself. */
    for (int i = 0; i < 320 * CELL_H * (ROWS - 1); i++)
        fb[i] = fb[i + 320 * CELL_H];
    api->fill_rect(0, CELL_H * (ROWS - 1), 320, CELL_H, bg);
    row = ROWS - 1;
    mark_dirty(0, ROWS);
}

static void newline(void)
{
    scroll_if_needed();
    col = 0;
    row++;
}

void __evo_console_putc(char c)
{
    AppAPI *api = evo_api();
    char s[2];

    switch (c) {
    case '\n': newline(); return;
    case '\r': col = 0; return;
    case '\b': if (col) col--; return;
    case '\f': clear_screen(); return;
    case '\t':
        do __evo_console_putc(' '); while (col & 7);
        return;
    default: break;
    }
    if (col >= COLS) newline();
    scroll_if_needed();
    api->fill_rect(col * CELL_W, row * CELL_H, CELL_W, CELL_H, bg);
    s[0] = c;
    s[1] = 0;
    api->draw_text(col * CELL_W, row * CELL_H + 1, s, fg, 1);
    mark_dirty(row, row + 1);
    col++;
}

void evo_console_clear(void)
{
    clear_screen();
    __evo_console_end();
}

void evo_console_at(int c, int r)
{
    col = c < 0 ? 0 : c >= COLS ? COLS - 1 : c;
    row = r < 0 ? 0 : r >= ROWS ? ROWS - 1 : r;
}

void evo_console_color(u16 new_fg, u16 new_bg)
{
    fg = new_fg;
    bg = new_bg;
}

void evo_console_autopresent(int enabled)
{
    manual_present = !enabled;
}

void evo_console_write(const char *s, size_t len)
{
    while (len--) __evo_console_putc(*s++);
    __evo_console_end();
}

int putchar(int c)
{
    __evo_console_putc((char)c);
    __evo_console_end();
    return (unsigned char)c;
}

int puts(const char *s)
{
    while (*s) __evo_console_putc(*s++);
    __evo_console_putc('\n');
    __evo_console_end();
    return 0;
}
