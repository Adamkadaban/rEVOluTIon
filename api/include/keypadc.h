/* CE keypadc-compatible input API for Evo apps using the C runtime.
 * Layout and constants follow the keypadc interface; keys are sampled from
 * the Evo held-key API instead of the CE hardware registers. */
#ifndef EVO_KEYPADC_H
#define EVO_KEYPADC_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t kb_key_t;
typedef uint16_t kb_lkey_t;

void kb_Scan(void);
kb_key_t kb_ScanGroup(uint8_t row);
uint8_t kb_AnyKey(void);
void kb_Reset(void);

typedef enum {
    MODE_0_IDLE = 0,
    MODE_1_INDISCRIMINATE,
    MODE_2_SINGLE,
    MODE_3_CONTINUOUS
} kb_scan_mode_t;

/* Mode is maintained in software; Evo has no keypad interrupt controller. */
extern volatile uint8_t kb_Config;
#define kb_SetMode(mode) (kb_Config = (uint8_t)((kb_Config & ~3u) | (mode)))
#define kb_GetMode()     (kb_Config & 3u)

volatile uint8_t *kb_evo_data(void);
#define kb_Data (kb_evo_data())
#define kb_DataArray (kb_evo_data())
#define kb_dataArray kb_DataArray
#define kb_group_0 0
#define kb_group_1 1
#define kb_group_2 2
#define kb_group_3 3
#define kb_group_4 4
#define kb_group_5 5
#define kb_group_6 6
#define kb_group_7 7
#define kb_IsDown(lkey) (kb_Data[(lkey) >> 8] & (uint8_t)(lkey))

/* Group 1 */
#define kb_Graph    (1u << 0)
#define kb_Trace    (1u << 1)
#define kb_Zoom     (1u << 2)
#define kb_Window   (1u << 3)
#define kb_Yequ     (1u << 4)
#define kb_2nd      (1u << 5)
#define kb_Mode     (1u << 6)
#define kb_Del      (1u << 7)
#define kb_Fenetre  kb_Window
#define kb_Fx       kb_Yequ
#define kb_Suppr    kb_Del

/* Group 2 */
#define kb_Sto      (1u << 1)
#define kb_Ln       (1u << 2)
#define kb_Log      (1u << 3)
#define kb_Square   (1u << 4)
#define kb_Recip    (1u << 5)
#define kb_Math     (1u << 6)
#define kb_Alpha    (1u << 7)
#define kb_TglExact kb_Recip

/* Group 3 */
#define kb_0        (1u << 0)
#define kb_1        (1u << 1)
#define kb_4        (1u << 2)
#define kb_7        (1u << 3)
#define kb_Comma    (1u << 4)
#define kb_Sin      (1u << 5)
#define kb_Apps     (1u << 6)
#define kb_GraphVar (1u << 7)
#define kb_Trig     kb_Sin
#define kb_Matrice  kb_Apps

/* Group 4 */
#define kb_DecPnt   (1u << 0)
#define kb_2        (1u << 1)
#define kb_5        (1u << 2)
#define kb_8        (1u << 3)
#define kb_LParen   (1u << 4)
#define kb_Cos      (1u << 5)
#define kb_Prgm     (1u << 6)
#define kb_Stat     (1u << 7)
#define kb_Resol    kb_Cos

/* Group 5 */
#define kb_Chs      (1u << 0)
#define kb_3        (1u << 1)
#define kb_6        (1u << 2)
#define kb_9        (1u << 3)
#define kb_RParen   (1u << 4)
#define kb_Tan      (1u << 5)
#define kb_Vars     (1u << 6)
#define kb_Frac     kb_Tan

/* Group 6 */
#define kb_Enter    (1u << 0)
#define kb_Add      (1u << 1)
#define kb_Sub      (1u << 2)
#define kb_Mul      (1u << 3)
#define kb_Div      (1u << 4)
#define kb_Power    (1u << 5)
#define kb_Clear    (1u << 6)
#define kb_Annul    kb_Clear

/* Group 7 */
#define kb_Down     (1u << 0)
#define kb_Left     (1u << 1)
#define kb_Right    (1u << 2)
#define kb_Up       (1u << 3)

/* Long key constants: group in high byte, mask in low byte. */
#define kb_KeyGraph     ((kb_lkey_t)(1u << 8 | kb_Graph))
#define kb_KeyTrace     ((kb_lkey_t)(1u << 8 | kb_Trace))
#define kb_KeyZoom      ((kb_lkey_t)(1u << 8 | kb_Zoom))
#define kb_KeyWindow    ((kb_lkey_t)(1u << 8 | kb_Window))
#define kb_KeyYequ      ((kb_lkey_t)(1u << 8 | kb_Yequ))
#define kb_Key2nd       ((kb_lkey_t)(1u << 8 | kb_2nd))
#define kb_KeyMode      ((kb_lkey_t)(1u << 8 | kb_Mode))
#define kb_KeyDel       ((kb_lkey_t)(1u << 8 | kb_Del))
#define kb_KeySto       ((kb_lkey_t)(2u << 8 | kb_Sto))
#define kb_KeyLn        ((kb_lkey_t)(2u << 8 | kb_Ln))
#define kb_KeyLog       ((kb_lkey_t)(2u << 8 | kb_Log))
#define kb_KeySquare    ((kb_lkey_t)(2u << 8 | kb_Square))
#define kb_KeyRecip     ((kb_lkey_t)(2u << 8 | kb_Recip))
#define kb_KeyMath      ((kb_lkey_t)(2u << 8 | kb_Math))
#define kb_KeyAlpha     ((kb_lkey_t)(2u << 8 | kb_Alpha))
#define kb_Key0         ((kb_lkey_t)(3u << 8 | kb_0))
#define kb_Key1         ((kb_lkey_t)(3u << 8 | kb_1))
#define kb_Key4         ((kb_lkey_t)(3u << 8 | kb_4))
#define kb_Key7         ((kb_lkey_t)(3u << 8 | kb_7))
#define kb_KeyComma     ((kb_lkey_t)(3u << 8 | kb_Comma))
#define kb_KeySin       ((kb_lkey_t)(3u << 8 | kb_Sin))
#define kb_KeyApps      ((kb_lkey_t)(3u << 8 | kb_Apps))
#define kb_KeyGraphVar  ((kb_lkey_t)(3u << 8 | kb_GraphVar))
#define kb_KeyDecPnt    ((kb_lkey_t)(4u << 8 | kb_DecPnt))
#define kb_Key2         ((kb_lkey_t)(4u << 8 | kb_2))
#define kb_Key5         ((kb_lkey_t)(4u << 8 | kb_5))
#define kb_Key8         ((kb_lkey_t)(4u << 8 | kb_8))
#define kb_KeyLParen    ((kb_lkey_t)(4u << 8 | kb_LParen))
#define kb_KeyCos       ((kb_lkey_t)(4u << 8 | kb_Cos))
#define kb_KeyPrgm      ((kb_lkey_t)(4u << 8 | kb_Prgm))
#define kb_KeyStat      ((kb_lkey_t)(4u << 8 | kb_Stat))
#define kb_KeyChs       ((kb_lkey_t)(5u << 8 | kb_Chs))
#define kb_Key3         ((kb_lkey_t)(5u << 8 | kb_3))
#define kb_Key6         ((kb_lkey_t)(5u << 8 | kb_6))
#define kb_Key9         ((kb_lkey_t)(5u << 8 | kb_9))
#define kb_KeyRParen    ((kb_lkey_t)(5u << 8 | kb_RParen))
#define kb_KeyTan       ((kb_lkey_t)(5u << 8 | kb_Tan))
#define kb_KeyVars      ((kb_lkey_t)(5u << 8 | kb_Vars))
#define kb_KeyEnter     ((kb_lkey_t)(6u << 8 | kb_Enter))
#define kb_KeyAdd       ((kb_lkey_t)(6u << 8 | kb_Add))
#define kb_KeySub       ((kb_lkey_t)(6u << 8 | kb_Sub))
#define kb_KeyMul       ((kb_lkey_t)(6u << 8 | kb_Mul))
#define kb_KeyDiv       ((kb_lkey_t)(6u << 8 | kb_Div))
#define kb_KeyPower     ((kb_lkey_t)(6u << 8 | kb_Power))
#define kb_KeyClear     ((kb_lkey_t)(6u << 8 | kb_Clear))
#define kb_KeyDown      ((kb_lkey_t)(7u << 8 | kb_Down))
#define kb_KeyLeft      ((kb_lkey_t)(7u << 8 | kb_Left))
#define kb_KeyRight     ((kb_lkey_t)(7u << 8 | kb_Right))
#define kb_KeyUp        ((kb_lkey_t)(7u << 8 | kb_Up))

#define kb_KeyFenetre   kb_KeyWindow
#define kb_KeyFx        kb_KeyYequ
#define kb_KeySuppr     kb_KeyDel
#define kb_KeyTglExact  kb_KeyRecip
#define kb_KeyTrig      kb_KeySin
#define kb_KeyMatrice   kb_KeyApps
#define kb_KeyResol     kb_KeyCos
#define kb_KeyFrac      kb_KeyTan
#define kb_KeyAnnul     kb_KeyClear
#define kb_Store        kb_Sto
#define kb_KeyStore     kb_KeySto
#define kb_KeyPgrm      kb_KeyPrgm

#ifdef __cplusplus
}
#endif

#endif
