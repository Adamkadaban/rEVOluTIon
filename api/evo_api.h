#ifndef EVO_API_H
#define EVO_API_H

typedef unsigned char  u8;
typedef signed char    s8;
typedef unsigned short u16;
typedef signed short   s16;
typedef unsigned int   u32;
typedef signed int     s32;

/* API table passed to app_main(AppAPI *api). Borrowed for the call; do not
 * modify it or retain table/fb pointers across launches.
 * `fb` is a 320x240 RGB565 back buffer (or direct OS surface on OOM).
 * Struct sizes: v3=124 B, v4=128 B, v5=132 B, v6=152 B.
 */
#define EVO_API_VERSION 6u
#define EVO_NO_TRANSPARENT (-1)
/* Text and draw_icon accept scales 1..EVO_TEXT_SCALE_MAX. */
#define EVO_TEXT_SCALE_MAX 0x0fffffff

typedef struct AppAPI {
    volatile u16 *fb;                                   /* 00: current RGB565 drawing surface */
    void (*clear)(u16 color);                           /* 04: fill whole drawing surface */
    void (*fill_rect)(int x, int y, int w, int h, u16 color);              /* 08: clipped fill */
    void (*draw_text)(int x, int y, const char *s, u16 color, int scale);  /* 12: transparent text */
    void (*draw_text_center)(int cx, int y, const char *s, u16 color, int scale); /* 16 */
    void (*draw_icon)(int x, int y, const unsigned char *bmp8, u16 color, int scale); /* 20 */
    u16  (*wait_key)(void);                             /* 24: block until key, returns raw scancode */
    u16  (*poll_key)(void);                             /* 28: non-blocking key read, 0 if none */
    void (*delay)(u32 units);                           /* 32: coarse busy wait */
    void (*get_time)(u32 *hour, u32 *minute);           /* 36: time of day, if it was set */
    void (*fill_round)(int x, int y, int w, int h, u16 color);             /* 40: clipped rounded rect */
    int  (*run_app)(int index);                         /* 44: run another app, return when it exits */
    u32  app_count;                                     /* 48: number of installed apps */
    void (*present)(void);                              /* 52: publish full frame; direct surface: no-op */
    u32  (*ticks)(void);                                /* 56: monotonic nominal ms */
    void (*delay_ms)(u32 ms);                           /* 60: interrupt-friendly ms wait */
    void (*fill_circle)(int cx, int cy, int r, u16 color);                 /* 64: clipped filled circle */
    void (*draw_line)(int x0, int y0, int x1, int y1, u16 color);          /* 68: clipped line */
    void (*draw_rect)(int x, int y, int w, int h, u16 color);              /* 72: 1px outline */
    void (*draw_pixel)(int x, int y, u16 color);        /* 76: clipped pixel */
    void (*draw_sprite)(int x, int y, int w, int h, const u16 *pixels,
                        int transparent);               /* 80: RGB565 sprite; transparent=-1 opaque */
    void (*draw_text_bg)(int x, int y, const char *s, u16 fg, u16 bg, int scale); /* 84 */
    u32  (*text_width)(const char *s, int scale);       /* 88: sum of CE glyph advances * scale */
    int  (*save_write)(int slot, const void *data, u32 len); /* 92: slots 0..3, <=256 B, persisted in PS; 0 ok, <0 err */
    int  (*save_read)(int slot, void *data, u32 len);   /* 96: copy at most len; return stored length, <0 err */
    u32  (*save_size)(int slot);                        /* 100: stored length, 0 empty */
    u32  api_version;                                   /* 104: version supplied by runtime */
    int  (*checkpoint)(void);                           /* 108: legacy no-op, returns 0 */
    int  (*set_time)(u32 hour, u32 minute);             /* 112: until the next restart; 0 ok or <0 invalid */
    void (*uninstall)(void);                            /* 116: remove tile, saved data, archive copies */
    int  (*ensure_persistent)(void);                    /* 120: legacy no-op, returns 1 */
    void (*present_rows)(u32 first, u32 rows);           /* 124 */
    int  (*key_down)(u16 key);                           /* 128 */
    /* Archive files: names are 1..8 letters or digits, starting with a letter.
     * file_find returns a direct pointer to the data in flash, valid until the
     * app exits or the file is replaced, and stores its length; 0 if missing.
     * Uploads from a computer: installer/install.py --file NAME=PATH. */
    const void *(*file_find)(const char *name, u32 *size);                 /* 132 */
    int  (*file_write)(const char *name, const void *data, u32 size);      /* 136: replace; 0 ok, -1 error, -2 full */
    int  (*file_delete)(const char *name);              /* 140: 0 ok, -1 missing */
    /* Go through all files, for example to find level packs. Start with
     * *cursor = 0; returns each file's data as file_find does, then 0. */
    const void *(*file_next)(u32 *cursor, char name[9], u32 *size);        /* 144 */
    u32  (*file_space)(void);                           /* 148: size of the largest file that fits now */
} AppAPI;

/* Raw key scancodes returned by wait_key()/poll_key(). */
#define K_DOWN   1
#define K_LEFT   2
#define K_RIGHT  3
#define K_UP     4
#define K_ENTER  9
#define K_CLEAR  15
#define K_ALPHA  48
#define K_2ND    54
#define K_MODE   55
#define K_DEL    56
#define K_F5     49
#define K_F4     50
#define K_F3     51
#define K_F2     52
#define K_F1     53

/* Raw digit scancodes 0..9 */
#define K_D0 33
#define K_D1 34
#define K_D2 26
#define K_D3 18
#define K_D4 35
#define K_D5 27
#define K_D6 19
#define K_D7 36
#define K_D8 28
#define K_D9 20

/* The other keys. The letter is the one that is printed above the key. */
#define K_TOGGLE 10     /* <> " */
#define K_ADD    11     /* W */
#define K_SUB    12     /* R */
#define K_MUL    13     /* M */
#define K_DIV    14     /* H */
#define K_NEG    17     /* (-), not the minus key */
#define K_RPAREN 21     /* L */
#define K_TAN    22     /* G */
#define K_VARS   23
#define K_DOT    25
#define K_LPAREN 29     /* K */
#define K_COS    30     /* F */
#define K_PRGM   31     /* C */
#define K_STAT   32
#define K_COMMA  37     /* J */
#define K_SIN    38     /* E */
#define K_FRAC   39     /* B: n/d */
#define K_XT     40     /* x/T */
#define K_STO    42     /* X */
#define K_LN     43     /* S */
#define K_LOG    44     /* N */
#define K_SQUARE 45     /* I */
#define K_POW    46     /* D: ^ */
#define K_MATH   47     /* A */

/* Declare each app entry point with: EVO_ENTRY { ... } */
#define EVO_ENTRY __attribute__((section(".text.entry"))) int app_main(AppAPI *api)

#endif
