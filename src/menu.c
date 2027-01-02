/* The options menu (F1).
 *
 * All options are in one table, options[] below, and a new one is one more entry there: the page it is on, what it is called, what it
 * does, and where the setting is, with its choices in words ("Off|On") or as a number.  Drawing it, changing it with keyboard, mouse
 * and controller, and "Reset all options" follow from that.  If a setting needs more than its new value, that is in settings_changed
 * (main.c), and so is what LuckyWild.ini calls it.
 */
#include "front.h"
#include "guns.h"
#include "devices.h"
#include "hdr.h"
#include "shader.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
extern int lw_recomp_enabled;
int lw_recomp_available(void);

bool menu_open;

enum { GAME, DISPLAY, AUDIO, CONTROLS, SYSTEM, CHEATS, PAGES };
static const char *const page_names[PAGES] = { "Game", "Display", "Audio", "Controls", "System", "Cheats" };

typedef struct {
    int page; const char *heading, *name, *about;
    int *value;                         /* the setting.  What it can be: */
    const char *choices;                /*   in words, "Off|On" for 0 and 1 */
    const char *(*words)(int k);        /*   or this has the words, from 0 on.  NULL: there are no more */
    const int *values;                  /*   if the setting itself is not 0, 1, 2... */
    double *number;                     /* or a setting with a fraction */
    double low, high, step;             /* a number, and its limits.  Then choices says "0 to 100%" */
    const char *format;
    bool (*shown)(void);                /* whether it does anything with the other settings as they are.  NULL: always */
    void (*picked)(void);               /* value is not the setting itself: this takes it over */
    void (*enter)(void), (*left)(void); /* instead of a setting: what Enter does, and Left.  Then choices says so, if about does not */
    const char *(*more)(void);          /* goes on after the value */
    const char *(*also)(void);          /* goes on after about */
    const char *(*trouble)(void);       /* in red: what is wrong, or NULL */
} option;

/* a text put together.  It lasts until some more have been made */
static const char *form(const char *fmt, ...)
{
    static char ring[32][300]; static int at; char *s = ring[at = (at + 1) % 32];
    va_list ap; va_start(ap, fmt); vsnprintf(s, sizeof ring[0], fmt, ap); va_end(ap);
    return s;
}

/* ================================================================== */
/* what some options need                                               */
/* ================================================================== */
static int the_shader(void) { return shd_find(cfg.shader); }         /* as chosen, even if it does not work.  0: Off, -1: it is not there any more */
static bool in_window(void) { return !cfg.fullscreen; }
static bool no_shader(void) { return the_shader() <= 0; }
static bool takes_hd(void) { return !no_shader() && !shd_arcade_only(the_shader()); }
static bool has_curve(void) { return shd_has_curve(the_shader()); }
static bool has_hdr(void) { return cfg.hdr != HDR_OFF; }
static bool with_vsync(void) { return cfg.fps_cap == 0; }
static bool stick_moves(void) { return dcfg.aim_mode == 0; }
static bool has_wheel(void) { return dcfg.wheel_guid[0] != 0; }

static const char *window_words(int k) { int w, h; if (k < 0 || k > 8) return NULL; window_size_for_scale(k + 1, &w, &h); return form("%dx%d", w, h); }
static int columns(void) { return LW_VIS_W + (cfg.aspect == 3 ? 2 * LW_WIDE : 0); }
static const char *scale_words(int k)
{
    int s = k ? k : own_scale();
    return k < 0 || k > 10 ? NULL : form(k ? "%dx = %dx%d" : "Auto (%dx = %dx%d)", s, columns() * s, LW_VIS_H * s);
}
static const char *picture_words(int k) { return k == 0 ? form("Arcade (%dx%d)", columns(), LW_VIS_H) : k == 1 ? form("HD (%dx%d)", columns() * SHD_HD_SCALE / 2, LW_VIS_H) : NULL; }
static const char *peak_words(int k) { return k < 0 || k >= PEAKS ? NULL : k ? form("%d nits", peaks[k]) : form("Auto (%d nits)", auto_peak()); }
static const char *paper_words(int k) { return k < 0 || k >= PAPERS ? NULL : form("%d nits", papers[k]); }
static const char *renderer_words(int k) { return k == 0 ? gpu_ok ? "GPU (OpenGL)" : "GPU (not available)" : k == 1 ? "CPU" : NULL; }
static const char *code_words(int k)
{
    if (!lw_recomp_available()) return k ? NULL : "Interpreted (not in this build)";
    return k == 0 ? "Recompiled (native C)" : k == 1 ? "Interpreted (Musashi)" : NULL;
}

static int shader_at;                   /* the_shader(), for the table */
static const char *shader_words(int k) { return k < 0 ? cfg.shader : k < shd_count() ? shd_name(k) : NULL; }
static void shader_picked(void) { snprintf(cfg.shader, sizeof cfg.shader, "%s", shd_id(shader_at)); }
static const char *shader_more(void) { return shader_trouble() ? " (does not work)" : shd_moves(the_shader()) ? " (not for light guns)" : ""; }
static const char *shader_about(void) { int i = the_shader(); return i < 0 ? "" : form("%s: %s.", shd_name(i), shd_about(i)); }

static const char *hdr_more(void) { static const char *const why[4] = { "", " (off in Windows)", " (not on this screen)", " (does not work)" }; return why[hdr_state()]; }
static const char *screen_says(void) { return hdr_screen_peak() ? form("Yours says %d nits.", hdr_screen_peak()) : ""; }

static void map_buttons(void) { map_start(); if (map_active()) menu_show(false); else osd("No controller connected"); }
static void first_buttons(void) { map_reset_defaults(); settings_changed(&cfg); osd("Controller buttons are as they were at first"); }
static const char *fire_buttons(void) { char b[36]; pad_map_describe(PA_FIRE, b, sizeof b); return form("Fire: %s", b); }

static void set_up_wheel(void) { menu_show(false); wiz_start(); }
static void remove_wheel(void) { wiz_clear(); settings_changed(&cfg); osd("Racing wheel setup removed"); }
static const char *wheel_name(void) { return has_wheel() ? form("%.30s%s", dcfg.wheel_name, dev_wheel_connected() ? "" : " - not connected") : "Not set up"; }

/* A page of its own (draw_guns): all guns and mice, and there the players pick theirs by pulling the trigger */
static bool gun_test;
bool menu_gun_test(void) { return menu_open && gun_test; }
static void show_guns(bool on) { gun_test = on; if (!on) guns_pick_end(); settings_changed(&cfg); }
static void open_guns(void) { show_guns(true); }
static void forget_guns(void) { guns_forget(); settings_changed(&cfg); osd("No guns are picked now: the Windows pointer aims for Lucky"); }
static const char *guns_text(void)
{
    static const char *const who[2] = { "Lucky", "Wild" }; char s[100] = "";
    if (guns_has(LUCKY) && guns_has(WILD)) return "Lucky and Wild picked";
    if (guns_picked(LUCKY) && guns_picked(WILD) && !guns_has(LUCKY) && !guns_has(WILD)) return "Neither is plugged in";
    for (int p = 0; p < 2; p++) if (guns_picked(p)) { size_t n = strlen(s); snprintf(s + n, sizeof s - n, "%s%s %s", n ? ", " : "", who[p], guns_has(p) ? "picked" : "not plugged in"); }
    return s[0] ? form("%s", s) : "No guns picked";
}

static const char *no_scores(void) { return "High scores are not saved once a cheat has been on, until the next start."; }

static bool sure;                       /* Enter was pressed once */
static void reset_all(void);
static const char *enter_again(void) { return sure ? "Enter again" : "Enter"; }

/* ================================================================== */
/* the options                                                          */
/* ================================================================== */
static const option options[] = {
{ GAME, NULL, "Free play", "On: a credit is added by itself, you only press Start. Off: insert coins as in the arcade.", &cfg.free_play, "Off (insert coins)|On (just press Start)" },
{ GAME, NULL, "Arcade service menu", "The machine's own menu for the operator. F2 opens and closes it too.", &ctl.test_mode, "Off|On" },
{ GAME, NULL, "\"Winners Don't Use Drugs\"", "Shows or hides this message of American arcade games from the 1990s.", &cfg.drugs_message, "Hidden|Shown" },

{ DISPLAY, "PICTURE", "Aspect ratio", "16:9 shows more at both sides. 4:3 is the arcade's own picture.", &cfg.aspect, "4:3 (arcade monitor)|Square pixels|Stretch to fill|16:9 widescreen" },
{ DISPLAY, "PICTURE", "Fullscreen", "Fills the screen, without a window frame. Alt+Enter does the same.", &cfg.fullscreen, "Off|On" },
{ DISPLAY, "PICTURE", "Window size", "How large the window is.", &cfg.window_scale, .words = window_words, .low = 1, .high = 9, .step = 1, .shown = in_window },
{ DISPLAY, "SHADER", "Shader", "", &shader_at, .words = shader_words, .picked = shader_picked, .more = shader_more, .also = shader_about, .trouble = shader_trouble },
{ DISPLAY, "SHADER", "Shader picture", "Arcade: the game's own picture. HD: five times as many columns, for finer outlines.", &cfg.shader_picture, .words = picture_words, .shown = takes_hd },
{ DISPLAY, "SHADER", "Screen curve", "Curved glass like an old monitor. Not for light guns, because the shots would miss.", &cfg.screen_curve, "Off|On", .shown = has_curve },
{ DISPLAY, "SHADER", "Internal resolution", "How finely the game draws its picture. Auto fits your screen.", &cfg.internal_scale, .words = scale_words, .shown = no_shader },
{ DISPLAY, "SHADER", "Final scaling", "How the picture is enlarged: sharp pixels or smooth edges.", &cfg.smooth, "Sharp (nearest)|Smooth", .shown = no_shader },
{ DISPLAY, "HDR", "HDR", "Bright things get brighter than white. Strong: explosions shine, and middle tones get brighter too.", &cfg.hdr, "Off|Subtle|Strong", .more = hdr_more, .trouble = hdr_trouble },
{ DISPLAY, "HDR", "Peak brightness", "The brightest your screen can show. Auto takes what the screen says, up to 1000 nits.", &cfg.hdr_peak, .words = peak_words, .values = peaks, .also = screen_says, .shown = has_hdr, .trouble = hdr_trouble },
{ DISPLAY, "HDR", "Paper white", "How bright normal white is, and with it the whole picture.", &cfg.hdr_paper, .words = paper_words, .values = papers, .shown = has_hdr, .trouble = hdr_trouble },
{ DISPLAY, "HDR", "Contrast", "Higher makes dark parts darker. 5 is normal.", &cfg.hdr_contrast, "0 to 10", .high = 10, .step = 1, .format = "%.0f", .shown = has_hdr, .trouble = hdr_trouble },
{ DISPLAY, "HDR", "Wide colours", "Stronger colours than the game had.", &cfg.hdr_wide, "Off|On", .shown = has_hdr, .trouble = hdr_trouble },
{ DISPLAY, "FRAME RATE", "Frame rate", "Game rate shows each of the game's pictures once. Best with G-Sync and FreeSync.", &cfg.fps_cap, "VSync (monitor rate)|60 fps|120 fps|144 fps|Unlimited|Game rate (G-Sync / FreeSync)" },
{ DISPLAY, "FRAME RATE", "Game speed", "Match display is smoothest. Exact arcade keeps the 60.61 Hz of the machine.", &cfg.game_speed, "Match display (smooth)|Exact arcade (60.61 Hz)", .shown = with_vsync },
{ DISPLAY, "FRAME RATE", "Show FPS", "Shows the frame rate in the top right corner.", &cfg.show_fps, "Off|On" },

{ AUDIO, NULL, "Volume", "How loud the game is.", &cfg.volume, "0 to 100%", .high = 100, .step = 10, .format = "%.0f%%" },
{ AUDIO, NULL, "Mute in the background", "No sound while another window is in front.", &cfg.mute_unfocused, "Off|On" },

{ CONTROLS, "LIGHT GUNS AND MOUSE", "Gun test", "Enter shows every gun and mouse, where it points and what is pressed. There you also pick a gun for each player.", .enter = open_guns, .left = forget_guns, .choices = "Left: forgets both", .more = guns_text },
{ CONTROLS, "LIGHT GUNS AND MOUSE", "Sinden border", "The white frame that Sinden guns need to find the screen.", &cfg.sinden_border, "Off|Thin|Medium|Thick", .values = (const int[]){ 0, 10, 20, 35 } },
{ CONTROLS, "LIGHT GUNS AND MOUSE", "Crosshairs", "Hide them to aim with the gun alone, as on the real machine.", &cfg.hide_crosshair, "Shown|Hidden (light gun)" },
{ CONTROLS, "LIGHT GUNS AND MOUSE", "Windows cursor", "The mouse pointer while you play.", &cfg.show_cursor, "Hidden|Shown" },
{ CONTROLS, "CONTROLLER", "Buttons", "Enter, then press the button you want for gas, brake, fire, start and coin.", .enter = map_buttons, .left = first_buttons, .choices = "Left: as they were at first", .more = fire_buttons },
{ CONTROLS, "CONTROLLER", "Aiming", "The stick moves the crosshair, or its position is the crosshair's position.", &dcfg.aim_mode, "Stick moves crosshair|Stick position = crosshair" },
{ CONTROLS, "CONTROLLER", "Aim speed", "How fast the stick moves the crosshair.", .number = &dcfg.aim_speed, .choices = "0.25 to 3.00", .low = 0.25, .high = 3, .step = 0.25, .format = "%.2f", .shown = stick_moves },
{ CONTROLS, "CONTROLLER", "Rumble", "Kicks on every shot, and rumbles with crashes and explosions.", &dcfg.rumble, "Off|Light|Strong" },
{ CONTROLS, "RACING WHEEL", "Wheel", "Enter starts the setup: turn the wheel, then press each pedal.", .enter = set_up_wheel, .left = remove_wheel, .choices = "Left: removes the setup", .more = wheel_name },
{ CONTROLS, "RACING WHEEL", "Sensitivity", "Raise it if the car turns too little. For a 900-degree wheel try 2.5 to 3.", .number = &dcfg.wheel_sens, .choices = "0.50 to 4.00", .low = 0.5, .high = 4, .step = 0.25, .format = "%.2f", .shown = has_wheel },
{ CONTROLS, "RACING WHEEL", "Force feedback", "How strongly the wheel pulls to the centre and jolts on crashes.", &dcfg.wheel_ffb, "Off|Light|Medium|Strong", .shown = has_wheel },
{ CONTROLS, "KEYBOARD", "Steering speed", "How fast the keys turn the wheel.", .number = &cfg.steer_speed, .choices = "1.0 to 8.0", .low = 1, .high = 8, .step = 0.5, .format = "%.1f" },

{ SYSTEM, NULL, "Renderer", "GPU takes the work off your processor. The pictures are almost the same.", &cfg.renderer, .words = renderer_words },
{ SYSTEM, NULL, "68000 code", "Recompiled is the fast one. Interpreted is for tests.", &lw_recomp_enabled, .words = code_words, .values = (const int[]){ 1, 0 } },
{ SYSTEM, NULL, "Pause in the background", "The game waits while another window is in front.", &cfg.pause_unfocused, "Off|On" },
{ SYSTEM, NULL, "Reset all options", "Puts every option back to where it was at first. Saves and high scores stay. It asks before it does.", .enter = reset_all, .more = enter_again },

{ CHEATS, NULL, "Infinite energy", "You still feel every hit, but the green bar stays full.", &cheat_energy, "Off|On", .trouble = no_scores },
{ CHEATS, NULL, "Infinite time", "The clock in the mirror stands still. The stage goes on until you catch the target.", &cheat_time, "Off|On", .trouble = no_scores },
};
#define OPTIONS (int)(sizeof options / sizeof options[0])

static bool is_number(const option *o) { return o->step > 0 && !o->words; }
static double get(const option *o) { return o->number ? *o->number : *o->value; }
static void set(const option *o, double v) { if (o->number) *o->number = v; else *o->value = (int)floor(v + 0.5); if (o->picked) o->picked(); }

/* choice k in words.  NULL: there are no more */
static const char *choice(const option *o, int k)
{
    if (o->words) return o->words(k);
    const char *s = o->choices;
    for (; s && k > 0; k--) { s = strchr(s, '|'); if (s) s++; }
    return s && k == 0 ? form("%.*s", (int)strcspn(s, "|"), s) : NULL;
}
static int count(const option *o) { int n = 0; while (choice(o, n)) n++; return n; }

static int present(const option *o)     /* which choice it is.  -1: none of them */
{
    int n = count(o), k = *o->value - (int)o->low;
    return o->values ? nearest(o->values, n, *o->value) : k >= 0 && k < n ? k : -1;
}

static void value_text(const option *o, char *out, size_t n)
{
    const char *v = o->enter ? "" : is_number(o) ? form(o->format, get(o)) : choice(o, present(o));
    snprintf(out, n, "%s%s", v ? v : form("%d", *o->value), o->more ? o->more() : "");
}

static void change(const option *o, int dir)
{
    settings_t old = cfg; double v;
    if (o->step) v = SDL_clamp(get(o) + dir * o->step, o->low, o->high);        /* stops at the ends, the others go in a circle */
    else {
        int n = count(o), k = present(o);
        k = ((k < 0 ? 0 : k) + n + dir) % n; v = o->values ? o->values[k] : k;
    }
    if (v == get(o)) return;
    set(o, v); settings_changed(&old);
}

/* ================================================================== */
/* the commands in the top row                                          */
/* ================================================================== */
static void slot_on(void) { settings_t old = cfg; next_slot(1); settings_changed(&old); }
enum { SAVE, LOAD, SLOT, RESET, QUIT, COMMANDS };
static const struct { const char *name, *key; SDL_Keycode sym; void (*run)(void); bool closes; } commands[COMMANDS] = {
    { "Save state", "F5", SDLK_F5, save_state, true }, { "Load state", "F7", SDLK_F7, load_state, true }, { "Slot", "F6", SDLK_F6, slot_on, false },
    { "Reset game", "F3", SDLK_F3, game_reset, true }, { "Quit", "", SDLK_UNKNOWN, end_game, false } };

static const char *command_name(int k) { return k == SLOT ? form("Slot %d", cfg.state_slot) : commands[k].name; }
static const char *about_command(int k)
{
    int s = cfg.state_slot; const char *empty = form("Slot %d is empty.", s);
    switch (k) {
    case SAVE: return form("Keeps the game as it is now. %s", state_exists(s) ? form("It replaces what is in slot %d.", s) : empty);
    case LOAD: return state_exists(s) ? form("Goes back to what was saved in slot %d.", s) : empty;
    case SLOT: return form("There are 9 slots for save states. Enter goes to the next one. %s", state_exists(s) ? form("Slot %d is in use.", s) : empty);
    case RESET: return "Starts the game again, as if you switched the machine off and on.";
    default: return "Ends the game. Esc does the same while you play.";
    }
}
static void run(int k) { commands[k].run(); if (commands[k].closes) menu_show(false); }

/* ================================================================== */
/* where the player is                                                  */
/* ================================================================== */
static enum { AT_COMMANDS, AT_PAGES, AT_OPTIONS } at = AT_OPTIONS;
static int command, page, chosen[PAGES];        /* chosen: an option of each page */
static int top; static bool follow = true;      /* the first line of the list that is drawn.  follow: it moves until the chosen option can be seen */

static bool is_shown(int i) { return options[i].page == page && (!options[i].shown || options[i].shown()); }
static int shown_options(int *list) { int n = 0; for (int i = 0; i < OPTIONS; i++) if (is_shown(i)) list[n++] = i; return n; }

/* The chosen option may be gone because of another one: then it is the one before it */
static const option *the_option(void)
{
    int *i = &chosen[page];
    while (*i > 0 && !is_shown(*i) && options[*i].page >= page) --*i;
    while (!is_shown(*i)) *i = (*i + 1) % OPTIONS;
    return &options[*i];
}

static void go_to(int where) { at = where; follow = true; }
static void turn_page(int dir) { page = (page + PAGES + dir) % PAGES; top = 0; follow = true; }

static void up_down(int dir)
{
    int list[OPTIONS], n = shown_options(list), k = 0; the_option();
    while (k < n - 1 && list[k] != chosen[page]) k++;
    /* in a circle: the commands, the tabs, and then the options */
    k = ((at == AT_OPTIONS ? 2 + k : (int)at) + dir + n + 2) % (n + 2);
    if (k >= 2) chosen[page] = list[k - 2];
    go_to(k >= 2 ? AT_OPTIONS : k);
}

static void left_right(int dir)
{
    const option *o = the_option();
    if (at == AT_COMMANDS) command = (command + COMMANDS + dir) % COMMANDS;
    else if (at == AT_PAGES) turn_page(dir);
    else if (!o->enter) change(o, dir);
    else if (dir < 0 && o->left) o->left();
}

static void enter(void)
{
    const option *o = the_option();
    if (at == AT_COMMANDS) run(command);
    else if (at == AT_PAGES) up_down(1);
    else if (o->enter) o->enter();
    else change(o, 1);
}

/* The settings as they were before LuckyWild.ini was read.  Controller buttons and wheel are not in here, because they have no value */
static double at_first[OPTIONS];
void menu_init(void) { for (int i = 0; i < OPTIONS; i++) if (!options[i].enter) at_first[i] = get(&options[i]); }

static void reset_all(void)
{
    if (!sure) { sure = true; return; }
    settings_t old = cfg; sure = false;
    for (int i = 0; i < OPTIONS; i++) if (!options[i].enter) set(&options[i], at_first[i]);
    settings_changed(&old); osd("All options are as they were at first");
}

/* ================================================================== */
/* keyboard, mouse, controller                                          */
/* ================================================================== */
static void forget(void) { sure = false; }       /* anything else was pressed */

void menu_show(bool on)
{
    if (gun_test) show_guns(false);
    menu_open = on; forget(); go_to(AT_OPTIONS); shader_at = the_shader();
    menu_changed();
}

static void leave_guns(void) { if (guns_picking() >= 0) { guns_pick_end(); settings_changed(&cfg); } else show_guns(false); }      /* one step back */

bool menu_key(const SDL_KeyboardEvent *e)
{
    SDL_Keycode k = e->keysym.sym; bool asked = sure, shift = e->keysym.mod & KMOD_SHIFT, go = k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE;
    if (gun_test) {
        if (e->repeat) {} else if (go) guns_pick(); else if (k == SDLK_ESCAPE) leave_guns(); else if (k == SDLK_F1) menu_show(false);
        return true;
    }
    if (go) { if (!e->repeat) enter(); return true; }
    forget();
    switch (k) {
    case SDLK_UP: up_down(-1); return true;
    case SDLK_DOWN: up_down(1); return true;
    case SDLK_LEFT: left_right(-1); return true;
    case SDLK_RIGHT: left_right(1); return true;
    case SDLK_TAB: turn_page(shift ? -1 : 1); go_to(AT_OPTIONS); return true;
    case SDLK_ESCAPE: case SDLK_F1: if (!e->repeat && !asked) menu_show(false); return true;
    default: break;
    }
    for (int i = 0; i < COMMANDS; i++) if (commands[i].sym == k && k != SDLK_UNKNOWN) {
        if (e->repeat) {} else if (i == SLOT && shift) { settings_t old = cfg; next_slot(-1); settings_changed(&old); } else run(i);
        return true;
    }
    return false;
}

void menu_pad(void)
{
    static unsigned was; static Uint32 next;
    unsigned now = dev_menu_input(), ways = now & (MI_UP | MI_DOWN | MI_LEFT | MI_RIGHT), fresh = now & ~was;
    if (fresh & ways) next = SDL_GetTicks() + 400;
    else if (ways && SDL_TICKS_PASSED(SDL_GetTicks(), next)) { fresh |= ways; next = SDL_GetTicks() + 80; }      /* held down: it goes on */
    was = now;
    if (wiz_active() || map_active() || !fresh) return;
    if (fresh & MI_MENU) { menu_show(!menu_open); return; }
    if (!menu_open) return;
    bool asked = sure;
    if (gun_test) { if (fresh & MI_ENTER) guns_pick(); else if (fresh & MI_BACK) leave_guns(); return; }
    if (fresh & MI_ENTER) { enter(); return; }
    forget();
    if (fresh & MI_BACK) { if (!asked) menu_show(false); return; }
    if (fresh & (MI_PAGE_BACK | MI_PAGE_ON)) { turn_page(fresh & MI_PAGE_BACK ? -1 : 1); go_to(AT_OPTIONS); }
    if (fresh & (MI_UP | MI_DOWN)) up_down(fresh & MI_UP ? -1 : 1);
    if (fresh & (MI_LEFT | MI_RIGHT)) left_right(fresh & MI_LEFT ? -1 : 1);
}

/* what can be clicked, as it was drawn the last time */
enum { ON_COMMAND, ON_TAB, ON_OPTION, ON_LEFT, ON_RIGHT };
static struct { SDL_Rect r; int what, i; } spots[COMMANDS + PAGES + OPTIONS + 2]; static int nspots;

void menu_click(int x, int y)
{
    SDL_Point p = { x, y }; int k = nspots - 1; bool asked = sure;
    if (gun_test) return;       /* there the triggers are tried */
    while (k >= 0 && !SDL_PointInRect(&p, &spots[k].r)) k--;
    sure = false;
    if (k < 0) return;
    int i = spots[k].i;
    switch (spots[k].what) {
    case ON_COMMAND: run(i); break;
    case ON_TAB: turn_page(i - page); go_to(AT_OPTIONS); break;
    case ON_OPTION: {
        bool again = at == AT_OPTIONS && chosen[page] == i;
        chosen[page] = i; go_to(AT_OPTIONS);
        if (again && options[i].enter) { sure = asked; options[i].enter(); }
        break;
    }
    default: left_right(spots[k].what == ON_LEFT ? -1 : 1); break;
    }
}

void menu_scroll(int notches) { if (gun_test) return; top += 3 * notches; follow = false; }      /* menu_draw keeps it within the list */

/* ================================================================== */
/* drawing                                                              */
/* ================================================================== */
/* All sizes here are in pixels of the font, which has 9x16 for each character, and begin at the corner of the menu */
enum { CHAR = 9, LINE = 17, ROW = 19, EDGE = 13 };
#define YELLOW 0xffc828
#define BAR 0xff54440f
#define WHITE 0xffffff
#define LIGHT 0xe6e6e6
#define GREY 0xb8b8b8
#define BLUE 0x88aaff
#define RED 0xff8866
static int S, X, Y;                     /* so many pixels of the screen for one of the font, and the corner */

static void put(int x, int y, u32 rgb, const char *s) { draw_text(X + x * S, Y + y * S, S, rgb, s); }
static void fill(int x, int y, int w, int h, u32 argb) { fill_rect(X + x * S, Y + y * S, w * S, h * S, argb); }
static void spot(int x, int y, int w, int h, int what, int i)
{
    if (nspots == (int)(sizeof spots / sizeof spots[0])) return;
    spots[nspots].r = (SDL_Rect){ X + x * S, Y + y * S, w * S, h * S }; spots[nspots].what = what; spots[nspots++].i = i;
}
/* at most n characters */
static void cut(char *s, int n) { if (n < 0) n = 0; if ((int)strlen(s) > n) { s[n] = 0; for (int i = 1; i <= 3 && i <= n; i++) s[n - i] = '.'; } }

/* the text in lines of n characters, cut between words, as long as there is room above bottom.  Returns where it ends.  rgb 0: only measures */
static int paragraph(int x, int y, int n, int bottom, u32 rgb, const char *s)
{
    char line[200]; if (n > 199) n = 199;
    for (;;) {
        while (*s == ' ') s++;
        if (!*s || n < 1 || y + LINE > bottom) return y;
        int l = (int)strlen(s);
        if (l > n) { l = n; while (l > 0 && s[l] != ' ') l--; if (!l) l = n; }
        snprintf(line, sizeof line, "%.*s", l, s); s += l;
        if (rgb) put(x, y, rgb, line);
        y += LINE;
    }
}

/* what the chosen option does, its choices, and what is wrong with it */
static void draw_about(int x, int y, int cols, int bottom, bool title)
{
    const option *o = at == AT_OPTIONS ? the_option() : NULL; char about[700], bad[300] = "", name[80];
    if (o) snprintf(about, sizeof about, "%s %s", o->about, o->also ? o->also() : "");
    else snprintf(about, sizeof about, "%s", at == AT_COMMANDS ? about_command(command) : "Left and Right go to another page, Down to its options.");
    if (o && o->trouble && o->trouble()) snprintf(bad, sizeof bad, "%s", o->trouble());
    if (title) { snprintf(name, sizeof name, "%s", o ? o->name : at == AT_COMMANDS ? command_name(command) : page_names[page]); cut(name, cols); put(x, y + 1, YELLOW, name); y += 29; }
    y = paragraph(x, y, cols, bottom, 0xffffcc, about);
    int red = bad[0] ? paragraph(x, 0, cols, bottom, 0, bad) + 10 : 0, room = (bottom - red - y - 12) / ROW;
    if (o && room > 0 && (is_number(o) || o->enter ? o->choices != NULL : true)) {
        int n = is_number(o) ? 1 : count(o), now = is_number(o) || o->enter ? -1 : present(o), first = n > room ? SDL_clamp(now - room / 2, 0, n - room) : 0;
        y += 12;
        for (int k = first; k < n && k < first + room; k++, y += ROW) {
            snprintf(name, sizeof name, "%s", is_number(o) ? o->choices : choice(o, k)); cut(name, cols - 2);
            if (k == now) put(x, y, YELLOW, ">");
            put(x + 2 * CHAR, y, k == now ? YELLOW : GREY, name);
        }
    }
    if (bad[0]) paragraph(x, y + 10, cols, bottom, RED, bad);
}

/* the list: headings and options */
typedef struct { const char *heading; int i; } row;
static int get_rows(row *r)
{
    int list[OPTIONS], n = shown_options(list), rows = 0; const char *last = "";
    for (int k = 0; k < n; k++) {
        const char *h = options[list[k]].heading;
        if (h && strcmp(h, last)) r[rows++] = (row){ last = h, -1 };
        r[rows++] = (row){ NULL, list[k] };
    }
    return rows;
}
static int rows_end(const row *r, int n, int from, int room)        /* the first one that there is no room for */
{
    for (; from < n; from++) { room -= ROW; if (room < 0) break; if (from + 1 < n && r[from + 1].heading) room -= ROW / 2; }
    return from;
}

static void draw_option(int i, int y, int right)
{
    const option *o = &options[i]; bool here = at == AT_OPTIONS && i == chosen[page]; char name[60], value[200];
    int end = right - 3 * CHAR, room = (end - EDGE) / CHAR;
    snprintf(name, sizeof name, "%s", o->name); cut(name, room); value_text(o, value, sizeof value); cut(value, room - (int)strlen(name) - 3);
    int w = (int)strlen(value) * CHAR, near = SDL_min(w / 2, 6 * CHAR);
    if (here) fill(4, y, right - 4, ROW, BAR);
    spot(4, y, right - 4, ROW, ON_OPTION, i);
    put(EDGE, y + 2, here ? WHITE : GREY, name); put(end - w, y + 2, here ? WHITE : LIGHT, value);
    if (!here) return;
    /* the arrows.  They can be clicked with some room around them: the left one moves with the length of the value, and light guns shake */
    if (!o->enter || o->left) { put(end - w - 2 * CHAR, y + 2, YELLOW, "<"); spot(end - w - 7 * CHAR, y, 7 * CHAR + (o->enter == open_guns ? 0 : near), ROW, ON_LEFT, i); }      /* the guns are not to be forgotten by a click on their names */
    if (!o->enter) { put(end + CHAR, y + 2, YELLOW, ">"); spot(end - near, y, right - end + near, ROW, ON_RIGHT, i); }
}

static void draw_list(int y, int bottom, int right)
{
    row r[OPTIONS * 2]; int n = get_rows(r), me = 0, room = bottom - y; the_option();
    while (me < n - 1 && r[me].i != chosen[page]) me++;
    top = SDL_clamp(top, 0, n - 1);
    if (follow) {
        while (top < me && rows_end(r, n, top, room) <= me) top++;
        if (top >= me) top = me > 0 && r[me - 1].heading && room >= 2 * ROW ? me - 1 : me;
    }
    while (top > 0 && rows_end(r, n, top - 1, room) == n) top--;       /* no empty room at the end */
    int end = rows_end(r, n, top, room), from = y;
    if (end < n && end > top + 1 && r[end - 1].heading) end--;         /* no heading alone at the end */
    for (int k = top; k < end; k++, y += ROW) {
        if (r[k].heading) { if (k > top) y += ROW / 2; put(EDGE, y + 2, 0xc79a1c, r[k].heading); }
        else draw_option(r[k].i, y, right);
    }
    if (top > 0) put(right, from + 2, YELLOW, "^");
    if (end < n) put(right, y - ROW + 2, YELLOW, "v");
}

/* the commands and the tabs, in as many rows as they need.  Returns where the line below them is */
static int draw_head(int w, int cols, bool low)
{
    int all = 0, right = w - EDGE, y = low ? 3 : 12, x;
    for (int k = 0; k < COMMANDS; k++) all += (int)strlen(command_name(k)) + 2;
    bool keys = cols >= all + 4 * 3 - 2;
    all += (keys ? 4 * 3 : 0) - 2;
    if (cols >= all + 14) put(EDGE, y, YELLOW, "LUCKY & WILD");
    x = cols >= all ? right - all * CHAR : EDGE;
    for (int k = 0; k < COMMANDS; k++) {
        const char *name = command_name(k); int l = (int)strlen(name), n = l + (keys && commands[k].key[0] ? 3 : 0);
        if (x + n * CHAR > right && x > EDGE) { x = EDGE; y += LINE; }
        bool here = at == AT_COMMANDS && k == command;
        if (here) fill(x - 4, y - 2, n * CHAR + 8, ROW, BAR);
        put(x, y, here ? WHITE : LIGHT, name);
        if (n > l) put(x + (l + 1) * CHAR, y, BLUE, commands[k].key);
        spot(x - CHAR, y - 4, (n + 2) * CHAR, LINE + 6, ON_COMMAND, k);
        x += (n + 2) * CHAR;
    }
    y += low ? 18 : 26; x = EDGE; all = 0;
    for (int k = 0; k < PAGES; k++) all += (int)strlen(page_names[k]);
    int pad = all + 4 * PAGES <= cols ? 2 : 1, high = low ? ROW : 27;
    for (int k = 0; k < PAGES; k++) {
        int n = (int)strlen(page_names[k]) + 2 * pad;
        if (x + n * CHAR > right && x > EDGE) { x = EDGE; y += high; }
        if (k == page) fill(x, y, n * CHAR, high, 0xff000000 | YELLOW);
        put(x + pad * CHAR, y + (high - 15) / 2, k == page ? 0x0b0b0d : LIGHT, page_names[k]);
        if (k == page && at == AT_PAGES) { put(x + (pad - 1) * CHAR / 2, y + (high - 15) / 2, 0x0b0b0d, "<"); put(x + n * CHAR - (pad + 1) * CHAR / 2, y + (high - 15) / 2, 0x0b0b0d, ">"); }
        spot(x, y, n * CHAR, high, ON_TAB, k);
        x += n * CHAR;
    }
    return y + high;
}

/* ---- the Gun test ---- */
static const char *const player_names[2] = { "Lucky", "Wild" };
static u32 colour_of(int player) { return player == LUCKY ? 0x40dcff : player == WILD ? 0xffa030 : LIGHT; }

/* where gun number k points: over everything, on the whole window */
static void draw_mark(const gun_info *g, int k)
{
    double gx = g->x, gy = g->y; int w, h; u32 c = 0xff000000 | colour_of(g->player);
    on_screen(&gx, &gy); out_size(&w, &h);
    if (!g->placed || gx < 0 || gy < 0 || gx >= w || gy >= h) return;
    int x = (int)gx - S / 2, y = (int)gy - S / 2, size = g->down & GUN_TRIGGER ? 7 * S : S;
    fill_rect(x - 11 * S, y, 8 * S, S, c); fill_rect(x + 4 * S, y, 8 * S, S, c); fill_rect(x, y - 11 * S, S, 8 * S, c); fill_rect(x, y + 4 * S, S, 8 * S, c);
    fill_rect(x - (size - S) / 2, y - (size - S) / 2, size, size, c);
    int lx = x + 6 * S, ly = y - 22 * S; const char *n = form("%d", k); int lw = ((int)strlen(n) * CHAR + 4) * S;
    if (lx + lw > w) lx = x - 6 * S - lw;
    if (ly < 0) ly = y + 6 * S;
    fill_rect(lx, ly, lw, 16 * S, c); draw_text(lx + 2 * S, ly, S, 0x0b0b0d, n);
}

static void draw_gun(const gun_info *g, int k, int y, int w, int cols)
{
    static const char *const buttons[] = { "Trigger", "Right", "Middle", "4", "5" };
    int right = w - EDGE, x = EDGE + 3 * CHAR; char s[200]; const char *who = g->player < 0 ? "nobody's" : player_names[g->player], *kind = g->gun ? "light gun" : "mouse";
    fill(EDGE - 2, y, 2 * CHAR + 4, LINE, 0xff000000 | colour_of(g->player)); put(EDGE + (k < 10 ? 4 : 0), y + 1, 0x0b0b0d, form("%d", k));
    snprintf(s, sizeof s, "%s", g->name); cut(s, cols - 3 - 22); put(x, y + 1, WHITE, s);
    put(right - (int)strlen(who) * CHAR, y + 1, colour_of(g->player), who); put(right - (10 + (int)strlen(kind)) * CHAR, y + 1, GREY, kind);
    for (int b = 0; b < 5; b++) {
        int n = (int)strlen(buttons[b]); bool lit = g->down >> b & 1;
        if (x + n * CHAR + 4 >= w) break;
        fill(x - 4, y + ROW + 1, n * CHAR + 8, LINE, lit ? 0xff000000 | YELLOW : 0xff2c2c34); put(x, y + ROW + 2, lit ? 0x0b0b0d : GREY, buttons[b]);
        x += n * CHAR + 14;
    }
    snprintf(s, sizeof s, "%s%s%s", g->past ? "past the edge" : "", g->past && g->usb[0] ? "   " : "", g->usb); cut(s, (right - x) / CHAR);
    put(right - (int)strlen(s) * CHAR, y + ROW + 2, g->past ? 0xffffcc : GREY, s);
}

static void draw_guns(int w, int h, int cols, bool low)
{
    rawgun_names();
    gun_info g[16]; int n = guns_list(g, 16), asked = guns_picking(), y = low ? 3 : 12, bottom = h - (low ? 4 : 30), high = low ? ROW : 27, k = 0;
    if (guns_new()) settings_changed(&cfg);         /* both have been picked */
    put(EDGE, y, YELLOW, "GUN TEST");
    y += low ? 18 : 26;
    const char *say = asked == LUCKY ? "Pull Lucky's trigger" : asked == WILD ? "Pull Wild's trigger" : "Move every gun or mouse, and pull its trigger"; char s[120];
    if (asked >= 0) fill(EDGE, y, w - 2 * EDGE, high, 0xff000000 | YELLOW);
    snprintf(s, sizeof s, "%s", say); cut(s, cols - 2); put(EDGE + (asked >= 0 ? 2 * CHAR : 0), y + (high - 15) / 2, asked >= 0 ? 0x0b0b0d : LIGHT, s);
    y += high; fill(0, y, w, 1, 0xff000000 | YELLOW); y += low ? 4 : 11;
    if (!n) y = paragraph(EDGE, y, cols, bottom, 0xffffcc, "No gun or mouse so far. Each one comes into this list with its first movement or shot.") + 8;
    for (; k < n && y + 2 * ROW <= bottom; k++, y += 2 * ROW + 8) draw_gun(&g[k], k + 1, y, w, cols);
    if (k < n) put(w - EDGE - 7 * CHAR, low ? 3 : 12, YELLOW, form("%d more", n - k));
    for (int p = 0; p < 2; p++) if (guns_picked(p) && !guns_has(p) && y + ROW <= bottom) {
        snprintf(s, sizeof s, "%s", guns_picked(p)); cut(s, cols - 3 - 26); put(EDGE + 3 * CHAR, y + 1, GREY, s);
        put(w - EDGE - (int)strlen(player_names[p]) * CHAR, y + 1, colour_of(p), player_names[p]); put(w - EDGE - 24 * CHAR, y + 1, RED, "not plugged in"); y += ROW + 8;
    }
    if (!low) {
        const char *now = osd_now(), *keys = asked == LUCKY ? "Esc: all stays as it was" : asked == WILD ? "Esc: only Lucky has a gun" : "Enter choose a gun for each player   Esc back", *pad = "Controller: A, B";
        fill(1, bottom, w - 2, 1, 0xff5c4a14); snprintf(s, sizeof s, "%s", now ? now : keys); cut(s, cols); put(EDGE, h - 22, now ? 0xffffaa : BLUE, s);
        if (!now && cols >= (int)(strlen(s) + strlen(pad)) + 3) put(w - EDGE - (int)strlen(pad) * CHAR, h - 22, BLUE, pad);
    }
    for (k = 0; k < n; k++) draw_mark(&g[k], k + 1);
}

static void draw_frame(int w, int h)
{
    fill(0, 0, w, 1, 0xff000000 | YELLOW); fill(0, h - 1, w, 1, 0xff000000 | YELLOW); fill(0, 1, 1, h - 2, 0xff000000 | YELLOW); fill(w - 1, 1, 1, h - 2, 0xff000000 | YELLOW);
}

void menu_draw(void)
{
    SDL_Rect a = menu_area();
    shader_at = the_shader(); nspots = 0;
    if (a.w < 200 || a.h < 150) return;         /* minimized */
    /* the largest text with which it all fits.  If that leaves no room at the side, the explanation goes below the list */
    for (S = a.h / 500; S > 1 && a.w / S < 560; S--) {}
    if (S < 1) S = 1;
    int aw = a.w / S, ah = a.h / S, w = SDL_min(aw - (aw > 880 ? 36 : 8), 924), h = SDL_min(ah - (ah >= 540 ? 40 : 8), 500), cols = (w - 2 * EDGE) / CHAR;
    bool wide = w >= 842, low = h < 300;
    X = a.x + (a.w - w * S) / 2; Y = a.y + (a.h - h * S) / 2;
    fill(0, 0, w, h, behind_text(0xf0)); draw_frame(w, h);
    if (gun_test) { draw_guns(w, h, cols, low); return; }
    int y = draw_head(w, cols, low), bottom = h - (low ? 4 : 30);
    fill(0, y, w, 1, 0xff000000 | YELLOW);
    y += low ? 4 : 11;
    if (wide) {
        int side = w - (w >= 900 ? 320 : 311);
        fill(side, y, 1, bottom - y, 0xff5c4a14);
        draw_list(y, bottom - 6, side - 9);
        draw_about(side + 15, y, (w - EDGE - side - 15) / CHAR, bottom - 4, true);
    } else {
        int side = bottom - SDL_clamp((bottom - y) * 2 / 5, 3 * LINE + 6, 170);
        draw_list(y, side - 2, w - EDGE);
        fill(1, side, w - 2, 1, 0xff5c4a14);
        draw_about(EDGE, side + 6, cols, bottom, false);
    }
    if (!low) {
        static const char *const keys[] = { "Up/Down choose   Left/Right change   Tab next page   F1/Esc close", "Left/Right change   F1/Esc close", "F1/Esc close" }, pad[] = "Controller: LB/RB, D-pad, A, B";
        const char *now = osd_now(); int k = 0;
        fill(1, bottom, w - 2, 1, 0xff5c4a14);
        if (now) { char line[256]; snprintf(line, sizeof line, "%s", now); cut(line, cols); put(EDGE, h - 22, 0xffffaa, line); }
        else {
            while (k < 2 && (int)strlen(keys[k]) > cols) k++;
            put(EDGE, h - 22, BLUE, keys[k]);
            if (!k && cols >= (int)(strlen(keys[0]) + strlen(pad)) + 3) put(w - EDGE - (int)strlen(pad) * CHAR, h - 22, BLUE, pad);
        }
    }
}
