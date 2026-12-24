/* Host stand-in for the parts of GraphX that Doom Nano CE uses. */
#ifndef SHIM_GRAPHX_H
#define SHIM_GRAPHX_H
#include <stdint.h>

#define GFX_LCD_WIDTH 320
extern uint8_t gfx_vbuffer[240][320];
extern uint16_t gfx_palette[256];

/* Same gray conversion as the port, so palettes compare exactly. */
static inline uint16_t gfx_RGBTo1555(unsigned r, unsigned g, unsigned b)
{
    (void)g; (void)b;
    r >>= 3;
    return (uint16_t)(r << 11 | (r << 1 | r >> 4) << 5 | r);
}

void gfx_SwapDraw(void);
void gfx_FillScreen(uint8_t color);
#define gfx_Begin() ((void)0)
#define gfx_End() ((void)0)
#define gfx_SetDrawBuffer() ((void)0)
#define gfx_BlitBuffer() ((void)0)
#define gfx_SetColor(c) ((void)0)
#define gfx_SetTextFGColor(c) ((void)0)
#define gfx_SetTextBGColor(c) ((void)0)
#define gfx_SetTextTransparentColor(c) ((void)0)
#define gfx_SetTextScale(x, y) ((void)0)
#endif
