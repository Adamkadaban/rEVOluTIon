/* The calculator side of the Game Boy emulator. */
#ifndef APP_H
#define APP_H

#include "evo_api.h"
#include "gb.h"

extern AppAPI *api;
extern Gb gb;

/* ---- video.c ---- */
enum { SCREEN_FIT, SCREEN_FILL, SCREEN_SMALL, SCREEN_MODES };
extern uint8_t screen_mode;
extern uint8_t picture[GB_H][GB_W];     /* the last frame that was drawn, as color indexes */
void video_line(Gb *gb, unsigned y, const uint8_t *pixels);
void video_reset(void);                 /* clear the border and draw everything again */
void video_repaint(void);               /* draw the last frame again */
void video_blank(void);                 /* the picture of a display that is off */
void video_preview(int x, int y);       /* the last frame in its original size */

/* ---- store.c ---- */
#define ROM_MAX 32

/* When a computer lists the files, the OS reads each one like a Python program, with
 * lengths of names from byte 8 on. It resets if those go too far. Zeros in bytes 8 to
 * 15 are safe, whatever follows. */
#define LISTABLE(type) _Static_assert(__builtin_offsetof(type, zero) == 8 && \
                                      sizeof ((type *)0)->zero == 8, "see LISTABLE")

typedef struct {
    char magic[4];                      /* "EGB1" */
    uint32_t crc, zero[2];
    uint16_t banks, stored;             /* 16 KB each; equal ones are stored once */
    uint8_t multicart, pad[3];
    char id[8];                         /* start of the file names */
    char title[24];
    uint16_t bank[];                    /* which stored bank it is */
} Rom;
LISTABLE(Rom);
#define ROM_PART_HEADER 16              /* "EGB2", crc, zero */

enum { SAVE_OK, SAVE_FULL, SAVE_ERROR };

int rom_list(const Rom **list);         /* how many there are */
int rom_open(const Rom *rom);           /* 0, or -1 if files are missing */
const uint8_t *rom_bank(Gb *gb, unsigned bank);

int store_init(void);                   /* after gb_open; -1: not enough memory */
void battery_load(void);
int battery_save(void);
void battery_note(void);                /* once for each frame: saves after the game did */
int state_save(char slot);
int state_load(char slot);              /* 0, or -1 if there is none */
int place_load(void);                   /* the state at exit, unless the game saved after it */
int state_exists(char slot);

typedef struct {
    char magic[4];                      /* "EGBC" */
    uint8_t version, screen, colors, speed;
    uint32_t zero[2];
    char last[8];                       /* Rom.id */
} Settings;
LISTABLE(Settings);
extern Settings settings;
void settings_load(void);
void settings_save(void);

/* ---- main.c ---- */
void notify(const char *text, int failed);

#endif
