#ifndef EVO_TI_GETKEY_H
#define EVO_TI_GETKEY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Waits for a key. Only the unshifted keys below are available; others return 0xFF.
 * [2nd] and [alpha] do not change the next key. */
uint16_t os_GetKey(void);

#define k_Right      0x01
#define k_Left       0x02
#define k_Up         0x03
#define k_Down       0x04
#define k_Enter      0x05
#define k_Clear      0x09
#define k_Del        0x0A
#define k_AppsMenu   0x2C
#define k_Prgm       0x2D
#define k_Zoom       0x2E
#define k_Stat       0x31
#define k_Math       0x32
#define k_Vars       0x35
#define k_Graph      0x44
#define k_Mode       0x45
#define k_Window     0x48
#define k_Yequ       0x49
#define k_Trace      0x5A
#define k_Add        0x80
#define k_Sub        0x81
#define k_Mul        0x82
#define k_Div        0x83
#define k_Expon      0x84
#define k_LParen     0x85
#define k_RParen     0x86
#define k_Comma      0x8B
#define k_Chs        0x8C
#define k_DecPnt     0x8D
#define k_0          0x8E
#define k_1          0x8F
#define k_2          0x90
#define k_3          0x91
#define k_4          0x92
#define k_5          0x93
#define k_6          0x94
#define k_7          0x95
#define k_8          0x96
#define k_9          0x97

#ifdef __cplusplus
}
#endif

#endif
