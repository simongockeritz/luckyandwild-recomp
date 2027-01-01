/* RetroArch shaders (.slangp) through librashader: see shader.c */
#ifndef LW_SHADER_H
#define LW_SHADER_H
#include <stdbool.h>

#define SHD_HD_SCALE 10         /* the game is drawn at this scale for the HD picture */

/* base_dir: the folder with librashader.dll and shaders\, ends with a slash.  getproc: finds OpenGL functions, NULL: no OpenGL */
void shd_init(const char *base_dir, void *(*getproc)(const char *name));
void shd_scan(void);            /* look again for the player's own presets */

/* the list for the menu.  0 is "Off" */
int  shd_count(void);
int  shd_find(const char *id);  /* -1: there is none of that name */
const char *shd_id(int i);      /* for LuckyWild.ini */
const char *shd_name(int i);
const char *shd_about(int i);   /* one line */
bool shd_arcade_only(int i);    /* always gets the 1x picture */
bool shd_has_curve(int i);
bool shd_own(int i);            /* one of the player's own: nothing is known about it */
bool shd_moves(int i);          /* things are not where the game draws them, even on a flat screen */

/* makes this shader the current one.  False if it does not work; then there is none, and shd_problem() says why */
bool shd_load(int i, bool curved);
const char *shd_problem(void);

/* Draws the game's picture (texture, size: 224 lines, or 224 * SHD_HD_SCALE for HD) through the current shader, at the size it
   has on the screen.  Returns a texture of that size, top line first like the game's; 0 if it fails.  Does nothing but return
   the last one if neither the picture (fresh) nor anything else has changed.  hdr: in 16-bit floating point, or bright parts would
   get visible steps */
unsigned shd_draw(unsigned tex, int w, int h, bool fresh, int out_w, int out_h, float aspect_y, bool hdr);
/* OpenGL is about to end, or has ended (gone), with everything in it.  The shader has to be loaded again, but not if it is to blame: it was new, and
   nothing else can be the reason (blame) */
void shd_lost(bool gone, bool blame);
bool shd_hung(void);            /* shd_load has just refused a shader because it had made the graphics driver restart */
void shd_close(void);

#endif
