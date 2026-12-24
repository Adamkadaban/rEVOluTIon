/* Host stand-in for keypadc; values are the Evo scancodes. */
#ifndef SHIM_KEYPADC_H
#define SHIM_KEYPADC_H
#define kb_KeyDown  1
#define kb_KeyLeft  2
#define kb_KeyRight 3
#define kb_KeyUp    4
#define kb_KeyClear 15
#define kb_Key2nd   54
#define kb_Scan() ((void)0)
int kb_IsDown(int key);
#endif
