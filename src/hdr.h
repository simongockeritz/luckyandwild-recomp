/* HDR: bright things get brighter than white.  See hdr.c */
#ifndef LW_HDR_H
#define LW_HDR_H
#include <stdbool.h>

enum { HDR_OFF, HDR_SUBTLE, HDR_STRONG };
typedef struct {
    int look;               /* HDR_... */
    int peak, paper;        /* nits: the brightest the screen can show, and white */
    double gamma;
    bool wide;              /* the game's colours are P3 (D65), not sRGB */
} hdr_settings;

/* base_dir: the folder of the game, ends with a slash.  getproc: finds OpenGL functions, NULL: no OpenGL.  Once more after OpenGL was started again */
void hdr_init(const char *base_dir, void *(*getproc)(const char *name));

/* In every turn of the main loop: begins or ends HDR, as the settings (want), Windows and the screen that the window is on allow.
   True while it is on */
bool hdr_update(void *window, bool want);
enum { HDR_FINE, HDR_WINDOWS_OFF, HDR_NO_SCREEN, HDR_ERROR };
int  hdr_state(void);               /* why it is not on although it is wanted */
const char *hdr_problem(void);      /* the same in words.  "" if there is none */
int  hdr_screen_peak(void);         /* what the screen says about itself, in nits.  0: unknown */

/* A picture.  hdr_begin returns the framebuffer to draw it into; 0: draw into the window, without HDR.  In there (1, 1, 1) is paper
   white and everything is as in SDR.  Only hdr_game draws brighter things: the game's picture (tex, as it is or from a shader) at
   x, y, w, h.  own: the picture as the game drew it, scale pixels for each of the arcade's, whose columns begin at first (16:9 has more
   at the sides).  hdr_show shows it all.
   True for the first one: from now on, nothing in the window itself can be seen */
unsigned hdr_begin(int w, int h);
void hdr_game(const hdr_settings *s, unsigned tex, unsigned own, int first, int scale, int x, int y, int w, int h, bool smooth);
bool hdr_show(const hdr_settings *s, bool vsync);

void hdr_swapped(void);             /* OpenGL has shown a picture in the window: an HDR picture that still covers it can go */
void hdr_close(void);
bool hdr_card_gone(void);           /* Direct3D has found the graphics card gone since the last time this was asked.  Then OpenGL is gone too, even if it does not say so */
/* Instead of hdr_close when OpenGL is gone.  True: HDR had begun, or tried to, less than ten seconds before, so it may be the reason.  After the second time in a
   row, or if the graphics driver was restarted too often, HDR waits until it is set to Off and on again */
bool hdr_lost(bool too_often);

#endif
