#ifndef EVO_TI_SCREEN_H
#define EVO_TI_SCREEN_H

/* The CE home screen functions, on the text console. It has 24 rows of 40 characters
 * where the CE has 10 of 26, and no status bar or cursor. */
#include <stdint.h>
#include "../evo_runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define os_ClrLCD()     evo_console_clear()
#define os_ClrLCDFull() evo_console_clear()
#define os_ClrHome()    evo_console_clear()
#define os_ClrHomeFull() evo_console_clear()
#define os_HomeUp()     evo_console_at(0, 0)
#define os_SetCursorPos(row, column) evo_console_at((column), (row))
#define os_NewLine()    evo_console_write("\n", 1)
#define os_EnableCursor()  ((void)0)
#define os_DisableCursor() ((void)0)

/* Always return 1; text that is too long wraps and scrolls. */
unsigned os_PutStrFull(const char *string);
unsigned os_PutStrLine(const char *string);

#ifdef __cplusplus
}
#endif

#endif
