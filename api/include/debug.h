#ifndef EVO_DEBUG_H
#define EVO_DEBUG_H

/* The CE's debug.h needs its emulator. Here all of it does nothing. */
#define dbg_printf(...)        ((void)0)
#define dbg_sprintf(...)       ((void)0)
#define dbg_ClearConsole()     ((void)0)
#define dbg_Debugger()         ((void)0)
#define dbg_WatchpointSet(...) ((void)0)
#define dbg_WatchpointRemoveAll() ((void)0)

#endif
