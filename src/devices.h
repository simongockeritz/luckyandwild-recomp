#ifndef LW_DEVICES_H
#define LW_DEVICES_H
#include "input.h"
#include <SDL.h>
#include <stdio.h>

typedef struct {
    int aim_mode;            /* 0 relative, 1 absolute */
    double aim_speed;
    double stick_deadzone;
    double wheel_sens;
    char wheel_guid[40], wheel_name[128];
    int wheel_axis, wheel_min, wheel_max, wheel_center;
    int gas_axis, gas_rest, gas_full;
    int brake_axis, brake_rest, brake_full;
    int wheel_start_btn, wheel_coin_btn;
    /* controller buttons: up to three inputs per action; SDL button numbers, or
       PAD_LT / PAD_RT for the triggers, -1 = none */
    int pad_map[5][3];
    int rumble;              /* 0 off, 1 light, 2 strong */
    int wheel_ffb;           /* wheel force feedback strength 0..3 */
} dev_settings;
enum { PA_GAS, PA_BRAKE, PA_FIRE, PA_START, PA_COIN, PA_COUNT };
#define PAD_LT 100
#define PAD_RT 101
extern const char *pad_action_names[PA_COUNT];
extern dev_settings dcfg;

void dev_init(void);
void dev_event(const SDL_Event *e, void (*osd)(const char *, ...));
void dev_apply(lw_controls *c, double dt, bool blocked, int ymin, int ymax);
void dev_mouse_moved(int player);     /* or a light gun: the controller no longer aims for this player */
/* for the options menu: what is down now on any controller */
enum { MI_UP = 1, MI_DOWN = 2, MI_LEFT = 4, MI_RIGHT = 8, MI_ENTER = 16, MI_BACK = 32, MI_PAGE_BACK = 64, MI_PAGE_ON = 128, MI_MENU = 256 };
unsigned dev_menu_input(void);
void dev_hold(void);         /* the menu was closed: buttons that are still down do nothing in the game until they are let go */
int  dev_pad_count(void);
bool dev_wheel_connected(void);
const char *dev_status(void);

bool wiz_active(void);
void wiz_start(void);
void wiz_update(int key);
int  wiz_lines(const char **out, char bufs[6][160]);
void wiz_live(char *buf, size_t n);
void wiz_clear(void);

/* rumble: once per emulated frame */
void dev_rumble(const lw_controls *c, float impact, bool active);
void dev_rumble_stop(void);
/* controller button remapping */
bool map_active(void);
void map_start(void);
void map_reset_defaults(void);
void map_update(int key);    /* 0 = poll, 2 = cancel */
void map_text(char *line1, size_t n1, char *line2, size_t n2);
void pad_map_describe(int action, char *out, size_t n);
void dev_load_kv(const char *k, const char *v);
void dev_save(FILE *f);
#endif
