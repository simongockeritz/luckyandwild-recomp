/* What main.c and the options menu (menu.c) share */
#ifndef LW_FRONT_H
#define LW_FRONT_H
#include "input.h"
#include <SDL.h>

typedef struct {
    int internal_scale;     /* 0 = auto */
    int fullscreen;
    int window_scale;       /* window size multiple of 288x224 (4:3 corrected) */
    int aspect;             /* 0 = 4:3 arcade monitor, 1 = square pixels, 2 = stretch, 3 = 16:9 with more to see at the sides */
    int smooth;             /* linear filtering for the final scale */
    int vsync;
    int volume;             /* 0..100 */
    int mute_unfocused;
    int pause_unfocused;
    int gun_mode;           /* 0 = mouse, 1 = two Sinden/absolute guns (raw input) */
    int sinden_border;      /* 0 = off, else thickness in tenths of a percent of screen height */
    int show_cursor;
    int drugs_message;
    double steer_speed;
    int show_fps;
    int renderer;           /* 0 = GPU (OpenGL), 1 = CPU */
    int game_speed;         /* 0 = match display refresh (smooth), 1 = exact arcade 60.61 Hz */
    int fps_cap;            /* display rate: 0 = VSync, 1 = 60, 2 = 120, 3 = 144, 4 = unlimited, 5 = one picture per game frame */
    int free_play;          /* keep credits topped up automatically */
    int hide_crosshair;     /* don't draw the game's crosshairs (for light guns) */
    int state_slot;         /* save state slot 1-9 */
    char shader[260];       /* "off", a preset from the list in shader.c, or a file in the shaders folder */
    int shader_picture;     /* what it gets: 0 = Arcade, 1 = HD */
    int screen_curve;       /* flat or curved, for the shaders that can do both */
    int hdr;                /* HDR_OFF, HDR_SUBTLE, HDR_STRONG */
    int hdr_peak;           /* nits, 0 = Auto: 1000, or the screen's own peak if that is lower, but at least 400 */
    int hdr_paper;          /* nits */
    int hdr_contrast;       /* 0-10 */
    int hdr_wide;           /* the game's colours are P3, not sRGB */
    char rom_path[1024];
} settings_t;

/* ---- main.c ---- */
extern settings_t cfg;                          /* LuckyWild.ini */
extern lw_controls ctl;
extern bool gpu_ok;                             /* the GPU renderer works */
extern int cheat_energy, cheat_time;            /* they are not in LuckyWild.ini: off at every start */
/* After a change in the menu: whatever does not follow cfg by itself.  old: cfg as it was before.  It is saved as well */
void settings_changed(const settings_t *old);
void menu_changed(void);                        /* the menu has just been opened or closed */

enum { PEAKS = 14, PAPERS = 11 };
extern const int peaks[PEAKS], papers[PAPERS];  /* for HDR, in nits.  The first peak is 0: Auto */
int nearest(const int *list, int n, int v);     /* which one of the list (n long) is nearest to v */
int auto_peak(void);                            /* what Auto gives */
const char *hdr_trouble(void), *shader_trouble(void);   /* what is wrong, or NULL */
int own_scale(void);                            /* what the game is drawn at without a shader */
void window_size_for_scale(int s, int *w, int *h);

void save_state(void);
void load_state(void);
bool state_exists(int slot);
void next_slot(int dir);
void game_reset(void);
void end_game(void);

SDL_Rect menu_area(void);                       /* where the menu may be, in pixels */
void draw_text(int x, int y, int scale, u32 rgb, const char *s);
void fill_rect(int x, int y, int w, int h, u32 argb);
u32 behind_text(u32 alpha);                     /* black that is a little see-through */
void osd(const char *fmt, ...);                 /* a message for the next seconds */
const char *osd_now(void);                      /* the one that is still to be shown, or NULL */

/* ---- menu.c ---- */
extern bool menu_open;
void menu_init(void);                           /* before LuckyWild.ini is read: remembers the settings as they are at first */
void menu_show(bool on);
bool menu_key(const SDL_KeyboardEvent *e);      /* false: the menu has no use for this key */
void menu_click(int x, int y);                  /* in pixels */
void menu_scroll(int notches);
void menu_pad(void);                            /* in every turn of the main loop, also while the menu is closed */
void menu_draw(void);

/* ---- rawgun_win.c ---- */
#ifdef _WIN32
void rawgun_init(void *hwnd);
void rawgun_message(void *hwnd, unsigned msg, Uint64 wp, Sint64 lp);
int  rawgun_get(int player, int *sx, int *sy, bool *trigger);  /* screen coords; returns 1 if assigned */
void rawgun_reset_assignments(void);
int  rawgun_count(void);
#else
static inline int  rawgun_get(int player, int *sx, int *sy, bool *trigger) { (void)player; (void)sx; (void)sy; (void)trigger; return 0; }
static inline void rawgun_reset_assignments(void) {}
static inline int  rawgun_count(void) { return 0; }
#endif
#endif
