/* Light guns and mice, each one by itself: which are plugged in, whose they are, where they point, and what is pressed on them.
 *
 * Here are only the rules, without any Windows code.  rawgun_win.c says what is plugged in and what comes from it, and tests/guns_test.c
 * does the same with made-up guns. */
#ifndef LW_GUNS_H
#define LW_GUNS_H
#include <stdbool.h>
#include <stdio.h>

enum { GUN_TRIGGER = 1, GUN_RIGHT = 2, GUN_MIDDLE = 4, GUN_4 = 8, GUN_5 = 16 };     /* buttons.  The trigger is the left one */
enum { LUCKY, WILD };
typedef struct { double x, y, w, h; } gun_rect;         /* in pixels of the desktop */

/* ---- what Windows says ---- */
/* id: Windows' handle, another one each time the gun is plugged in.  path: the same one as long as it is in the same USB port */
void guns_plugged(const void *id, const char *path);
void guns_unplugged(const void *id);
void guns_point(const void *id, int x, int y, gun_rect screen);     /* a light gun: 0 to 65535 across the screen */
void guns_move(const void *id, double dx, double dy);               /* a mouse: so many pixels further */
void guns_press(const void *id, unsigned down, unsigned up);        /* buttons that have just been pressed or let go */
void guns_front(bool in_front);                                     /* false: another window is, and the guns do nothing */
void guns_let_go(void);                                             /* Windows will not say when the buttons are let go */
bool guns_known(const void *id);
void guns_still_here(bool (*here)(const void *id));                 /* unplugs all others */
const void *guns_nameless(const char **path);                       /* one of the list that has no name yet, or NULL: then path is NULL too */
void guns_named(const void *id, const char *name);
void guns_left_handed(bool yes);                                    /* Windows swaps the left and right button of mice */

/* ---- whose gun is which ---- */
void guns_pick(void);                   /* from now on the next trigger is Lucky's, and the one of another gun after that is Wild's */
int  guns_picking(void);                /* whose trigger is asked for, or -1 */
void guns_pick_end(void);               /* without waiting any longer.  If Lucky's has been pulled, only Lucky has a gun then; if not, all stays as it was */
void guns_forget(void);                 /* nobody has a gun of their own: the Windows pointer aims for Lucky */
const char *guns_picked(int player);    /* its name, or NULL.  It may be unplugged */
bool guns_has(int player);              /* picked, and plugged in */
bool guns_new(void);                    /* true once after guns have been picked: this is to be saved */

/* for LuckyWild.ini */
bool guns_load(const char *key, const char *value);
void guns_save(FILE *f);

/* ---- what they do in the game ---- */
typedef struct {
    gun_rect window, picture;           /* the game's window and its picture */
    int margin;                         /* so many of the game's pixels more on each side of its 288: 16:9 */
    bool playing;                       /* not in a menu */
    double xmin, xmax, ymin, ymax;      /* where the crosshairs can be, in the game's pixels */
} gun_view;
typedef struct { double x, y; unsigned down; bool fires_anywhere; } gun_pointer;      /* the Windows pointer.  fires_anywhere: also beside the picture */
typedef struct {
    bool aims, moved;                   /* aims: x and y are this player's crosshair.  moved: it is somewhere else than the last time */
    double x, y;
    bool trigger, gas, start;
} gun_player;
/* once for each picture: what both players do with guns and mice */
void guns_read(const gun_view *v, const gun_pointer *pointer, gun_player out[2]);
void guns_hold(unsigned pointer);       /* the menu was closed: buttons that are still down do nothing in the game until they are let go */
void guns_to_picture(const gun_view *v, double x, double y, double *nx, double *ny);

/* ---- for the Gun test ---- */
typedef struct {
    const char *name; char usb[16];     /* usb: "USB 2341:8042", or "" */
    bool gun;                           /* it says where it points.  A mouse only says how far it was moved */
    bool past;                          /* the last time, that was past the edge of the screen */
    int player;                         /* LUCKY, WILD, or -1.  As long as Lucky has no gun of his own, all that is not Wild's is his */
    bool placed; double x, y;           /* where it points, in pixels of the desktop, if that is known yet */
    unsigned down;
} gun_info;
int  guns_list(gun_info *out, int n);   /* all that are plugged in and have sent something.  Returns how many */

#endif
