/* Lucky & Wild - SDL2 frontend */
#include "lw.h"
#include "input.h"
#include "font.h"
#include "devices.h"
#include <SDL.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#include <windows.h>
#include <commdlg.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <stdarg.h>
#include "gpu_frame.h"
#include "gl_api.h"
#include "shader.h"
#include "hdr.h"
int lw_gpu_init(const lw_roms *r);
extern int lw_recomp_enabled;
int lw_recomp_available(void);
unsigned lw_gpu_render(const lw_gpu_frame *f, int scale);
const char *lw_gpu_error(void);
int glp_init(void); void glp_begin(unsigned fbo, int w, int h); void glp_resume(void); void glp_fill(int x, int y, int w, int h, u32 argb);
void glp_rect_outline(int x, int y, int w, int h, u32 argb); void glp_text(int x, int y, int scale, u32 rgb, const char *s);
void glp_game(unsigned tex, int x, int y, int w, int h, bool flip_v, bool smooth);
extern int lw_hide_crosshair;
unsigned glp_upload(const u32 *argb, int w, int h);

void lw_video_set_threads(int n);
int  lw_video_scale(void);
int  lw_sound_buffered(void);
void lw_sound_set_frame_samples(double n);
bool lw_mcu_present(void);
#ifdef _WIN32
void rawgun_init(void *hwnd);
void rawgun_message(void *hwnd, unsigned msg, Uint64 wp, Sint64 lp);
int  rawgun_get(int player, int *sx, int *sy, bool *trigger);  /* screen coords; returns 1 if assigned */
void rawgun_reset_assignments(void);
int  rawgun_count(void);
#endif

/* ================================================================== */
/* settings                                                            */
/* ================================================================== */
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

static settings_t cfg = {
    .internal_scale = 0, .fullscreen = 0, .window_scale = 3, .aspect = 0,
    .smooth = 0, .vsync = 1, .volume = 100, .mute_unfocused = 1, .pause_unfocused = 0,
    .gun_mode = 0, .sinden_border = 0, .show_cursor = 0, .drugs_message = 1, .steer_speed = 3.0,
    .show_fps = 0, .renderer = 0, .game_speed = 0, .fps_cap = 0, .free_play = 0, .hide_crosshair = 0, .state_slot = 1, .shader = "off", .hdr_paper = 200, .hdr_contrast = 5, .rom_path = ""
};

/* With G-Sync or FreeSync the display waits for the picture, so showing each game frame once, at the game's own
   rate, keeps every frame up equally long.  VSync stays on: it costs nothing below the display's top rate. */
#define CAP_GAME_RATE 5
static int want_vsync(void) { return cfg.fps_cap == 0 || cfg.fps_cap == CAP_GAME_RATE; }

static char base_dir[1024];
static void path_in_base(char *out, size_t n, const char *name) { snprintf(out, n, "%s%s", base_dir, name); }

static void trim(char *s)
{
    char *p = s; while (*p && isspace((unsigned char)*p)) p++;
    memmove(s, p, strlen(p) + 1);
    size_t l = strlen(s); while (l && isspace((unsigned char)s[l - 1])) s[--l] = 0;
}

static const int peaks[] = { 0 /* Auto */, 400, 500, 600, 700, 800, 900, 1000, 1200, 1400, 1600, 2000, 3000, 4000 }, papers[] = { 80, 100, 120, 150, 200, 250, 300, 350, 400, 500, 600 };
#define PEAKS (int)(sizeof peaks / sizeof peaks[0])
#define PAPERS (int)(sizeof papers / sizeof papers[0])

/* the value of the list (n long) that is nearest to v (dir 0), or the next one above or below it, in a circle */
static int from_list(const int *list, int n, int v, int dir)
{
    int k = dir > 0 ? 0 : n - 1;
    if (dir > 0) { for (int i = n - 1; i >= 0; i--) if (list[i] > v) k = i; }
    else if (dir < 0) { for (int i = 0; i < n; i++) if (list[i] < v) k = i; }
    else for (int i = 0; i < n; i++) if (abs(list[i] - v) < abs(list[k] - v)) k = i;
    return list[k];
}

static void load_settings(void)
{
    char p[1100]; path_in_base(p, sizeof p, "LuckyWild.ini");
    FILE *f = fopen(p, "r");
    if (!f) return;
    char line[1200];
    bool new_format = false, have_cap = false;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        *eq = 0; char *k = line, *v = eq + 1; trim(k); trim(v);
#define I(name) if (!strcmp(k, #name)) cfg.name = atoi(v);
        I(internal_scale) I(fullscreen) I(window_scale) I(aspect) I(smooth) I(vsync) I(volume)
        I(mute_unfocused) I(pause_unfocused) I(gun_mode) I(sinden_border) I(show_cursor) I(drugs_message) I(show_fps) I(renderer) I(game_speed) I(fps_cap) I(free_play) I(state_slot) I(hide_crosshair) I(shader_picture) I(screen_curve)
        I(hdr) I(hdr_peak) I(hdr_paper) I(hdr_contrast) I(hdr_wide)
#undef I
        if (!strcmp(k, "renderer")) new_format = true;
        if (!strcmp(k, "fps_cap")) have_cap = true;
        if (!strcmp(k, "steer_speed")) cfg.steer_speed = atof(v);
        if (!strcmp(k, "shader")) snprintf(cfg.shader, sizeof cfg.shader, "%s", *v ? v : "off");
        if (!strcmp(k, "rom_path")) snprintf(cfg.rom_path, sizeof cfg.rom_path, "%s", v);
        dev_load_kv(k, v);
    }
    fclose(f);
    if (cfg.hdr < HDR_OFF || cfg.hdr > HDR_STRONG) cfg.hdr = HDR_OFF;
    if (cfg.hdr_contrast < 0 || cfg.hdr_contrast > 10) cfg.hdr_contrast = 5;
    if (cfg.hdr_peak) cfg.hdr_peak = from_list(peaks, PEAKS, cfg.hdr_peak, 0);
    cfg.hdr_paper = from_list(papers, PAPERS, cfg.hdr_paper, 0);
    if (!have_cap) cfg.fps_cap = cfg.vsync ? 0 : 4;
    if (!new_format) cfg.smooth = 0;   /* settings from the first test build: switch to the new Sharp default */
}

static void save_settings(void)
{
    char p[1100]; path_in_base(p, sizeof p, "LuckyWild.ini");
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "; Lucky & Wild settings (most can be changed in game with F1)\n");
    fprintf(f, "[video]\n");
    fprintf(f, "; internal_scale: 0 = auto (matches your screen), 1-10 = 288x224 times that\n");
    fprintf(f, "internal_scale=%d\nfullscreen=%d\nwindow_scale=%d\n", cfg.internal_scale, cfg.fullscreen, cfg.window_scale);
    fprintf(f, "; aspect: 0 = 4:3 like the arcade monitor, 1 = square pixels, 2 = stretch, 3 = 16:9 widescreen\n");
    fprintf(f, "aspect=%d\nsmooth=%d\nvsync=%d\nshow_fps=%d\n", cfg.aspect, cfg.smooth, cfg.vsync, cfg.show_fps);
    fprintf(f, "; shader: off, a preset (pick it with F1), or a .slangp file in the shaders folder\nshader=%s\n", cfg.shader);
    fprintf(f, "; shader_picture: 0 = Arcade (288x224, at 16:9 384x224), 1 = HD (five times as wide)\nshader_picture=%d\n; screen_curve: 1 = curved screen (not for light guns)\nscreen_curve=%d\n", cfg.shader_picture, cfg.screen_curve);
    fprintf(f, "; hdr: 0 = off, 1 = subtle, 2 = strong, on a screen with HDR that is on in Windows\nhdr=%d\n; hdr_peak, hdr_paper (white): in nits.  hdr_peak 0 = Auto: 1000, or the screen's own peak if that is lower, but at least 400\nhdr_peak=%d\nhdr_paper=%d\n", cfg.hdr, cfg.hdr_peak, cfg.hdr_paper);
    fprintf(f, "; hdr_contrast: 0-10.  hdr_wide: 1 = more colourful, the game's colours are read as P3\nhdr_contrast=%d\nhdr_wide=%d\n", cfg.hdr_contrast, cfg.hdr_wide);
    fprintf(f, "; renderer: 0 = GPU (OpenGL), 1 = CPU\nrenderer=%d\n; game_speed: 0 = match the display refresh (smoothest), 1 = exact arcade speed 60.61 Hz\ngame_speed=%d\n; fps_cap (display frame rate): 0 = VSync, 1 = 60, 2 = 120, 3 = 144, 4 = unlimited, 5 = one picture per game frame (for G-Sync / FreeSync displays). The game itself always runs at 60.61 Hz\nfps_cap=%d\n", cfg.renderer, cfg.game_speed, cfg.fps_cap);
    fprintf(f, "[audio]\nvolume=%d\nmute_unfocused=%d\npause_unfocused=%d\n", cfg.volume, cfg.mute_unfocused, cfg.pause_unfocused);
    fprintf(f, "[guns]\n; gun_mode: 0 = mouse / one Sinden gun, 1 = two Sinden guns (each gun is its own device)\n");
    fprintf(f, "gun_mode=%d\nsinden_border=%d\nshow_cursor=%d\n; hide_crosshair: 1 = the game draws no crosshairs (aim with the light gun alone)\nhide_crosshair=%d\n", cfg.gun_mode, cfg.sinden_border, cfg.show_cursor, cfg.hide_crosshair);
    fprintf(f, "[game]\n; free_play: 1 = a credit is added automatically, just press Start\nfree_play=%d\nstate_slot=%d\ndrugs_message=%d\nsteer_speed=%.2f\nrom_path=%s\n", cfg.free_play, cfg.state_slot, cfg.drugs_message, cfg.steer_speed, cfg.rom_path);
    dev_save(f);
    fclose(f);
}

/* ================================================================== */
/* controls (controls.ini, SDL key names)                              */
/* ================================================================== */
enum {
    A_STEER_LEFT, A_STEER_RIGHT, A_GAS, A_BRAKE, A_P1_FIRE, A_P2_FIRE, A_START1, A_START2,
    A_COIN1, A_COIN2, A_SERVICE_COIN, A_TEST, A_P2_LEFT, A_P2_RIGHT, A_P2_UP, A_P2_DOWN, A_COUNT
};
static const char *action_names[A_COUNT] = {
    "steer_left", "steer_right", "gas", "brake", "p1_fire", "p2_fire", "start1", "start2",
    "coin1", "coin2", "service_coin", "test_mode_toggle", "p2_aim_left", "p2_aim_right", "p2_aim_up", "p2_aim_down"
};
static const char *action_defaults[A_COUNT] = {
    "Left,A", "Right,D", "Up,W", "Down,S", "Space", "Right Ctrl", "1,Return", "2",
    "5,C", "6", "F4", "F2", "J", "L", "I", "K"
};
#define MAX_BIND 4
static SDL_Scancode binds[A_COUNT][MAX_BIND];

static void parse_binds(int a, const char *list)
{
    for (int i = 0; i < MAX_BIND; i++) binds[a][i] = SDL_SCANCODE_UNKNOWN;
    char buf[256]; snprintf(buf, sizeof buf, "%s", list);
    int n = 0;
    for (char *tok = strtok(buf, ","); tok && n < MAX_BIND; tok = strtok(NULL, ",")) {
        trim(tok);
        SDL_Scancode sc = SDL_GetScancodeFromName(tok);
        if (sc != SDL_SCANCODE_UNKNOWN) binds[a][n++] = sc;
    }
}

static void load_controls(void)
{
    for (int a = 0; a < A_COUNT; a++) parse_binds(a, action_defaults[a]);
    char p[1100]; path_in_base(p, sizeof p, "controls.ini");
    FILE *f = fopen(p, "r");
    if (!f) {
        f = fopen(p, "w");
        if (f) {
            fprintf(f, "; Lucky & Wild keyboard controls. Use key names, up to 4 per action, separated by commas.\n");
            fprintf(f, "; Examples of names: A, Left, Right Ctrl, Left Shift, Space, Return, Keypad 5, F4\n");
            fprintf(f, "; The mouse always aims player 1's gun (left button fires). See CONTROLS.md.\n");
            for (int a = 0; a < A_COUNT; a++) fprintf(f, "%s=%s\n", action_names[a], action_defaults[a]);
            fclose(f);
        }
        return;
    }
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq || line[0] == ';' || line[0] == '#') continue;
        *eq = 0; char *k = line, *v = eq + 1; trim(k); trim(v);
        for (int a = 0; a < A_COUNT; a++) if (!strcmp(k, action_names[a])) parse_binds(a, v);
    }
    fclose(f);
}

static bool action_down(const Uint8 *ks, int a)
{
    for (int i = 0; i < MAX_BIND; i++) if (binds[a][i] != SDL_SCANCODE_UNKNOWN && ks[binds[a][i]]) return true;
    return false;
}

/* ================================================================== */
/* globals                                                             */
/* ================================================================== */
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex, *font_tex;
static int tex_w, tex_h;
static lw_roms roms;
static lw_machine machine;
static lw_controls ctl;
static bool menu_open, paused, focused = true, quit;
static char osd_text[256]; static Uint32 osd_until;
static SDL_Rect game_rect;
static int auto_scale = 4;
static double fps_measured, fps_display = 60, fps_game = 60;
static bool use_gl, gpu_ok;
static SDL_GLContext glctx;
static unsigned gpu_tex, cpu_tex;
static bool hdr_on;

static void out_size(int *w, int *h)
{
    if (use_gl) SDL_GL_GetDrawableSize(win, w, h); else SDL_GetRendererOutputSize(ren, w, h);
}

static void osd(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vsnprintf(osd_text, sizeof osd_text, fmt, ap); va_end(ap);
    osd_until = SDL_GetTicks() + 2500;
}

static void error_box(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Lucky & Wild", msg, NULL);
}

/* ================================================================== */
/* ROM discovery                                                        */
/* ================================================================== */
static bool file_exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) { fclose(f); return true; } return false; }

static bool ask_for_zip(char *out, size_t n)
{
#ifdef _WIN32
    OPENFILENAMEA ofn; char buf[1024] = "luckywld.zip";
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.lpstrFilter = "Lucky & Wild ROM set (luckywld.zip)\0luckywld.zip;*.zip\0All files\0*.*\0";
    ofn.lpstrFile = buf; ofn.nMaxFile = sizeof buf;
    ofn.lpstrTitle = "Find your Lucky & Wild ROM set (luckywld.zip)";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) { snprintf(out, n, "%s", buf); return true; }
#else
    (void)out; (void)n;
#endif
    return false;
}

static bool find_roms(char *zip, size_t zn, char *mcu, size_t mn)
{
    char p[1100];
    path_in_base(p, sizeof p, "luckywld.zip");
    if (file_exists(p)) snprintf(zip, zn, "%s", p);
    else {
        path_in_base(p, sizeof p, "roms/luckywld.zip");
        if (file_exists(p)) snprintf(zip, zn, "%s", p);
        else if (cfg.rom_path[0] && file_exists(cfg.rom_path)) snprintf(zip, zn, "%s", cfg.rom_path);
        else {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Lucky & Wild",
                "Lucky & Wild needs your MAME ROM set, luckywld.zip.\n\nPick it in the next window. "
                "namcoc68.zip (the I/O chip ROM) must be in the same folder.", NULL);
            if (!ask_for_zip(zip, zn)) return false;
            snprintf(cfg.rom_path, sizeof cfg.rom_path, "%s", zip);
        }
    }
    /* namcoc68.zip next to luckywld.zip, or next to the exe */
    snprintf(p, sizeof p, "%s", zip);
    char *slash = strrchr(p, '\\'); char *s2 = strrchr(p, '/'); if (s2 > slash) slash = s2;
    if (slash) snprintf(slash + 1, sizeof p - (slash + 1 - p), "namcoc68.zip"); else snprintf(p, sizeof p, "namcoc68.zip");
    if (file_exists(p)) snprintf(mcu, mn, "%s", p);
    else { path_in_base(p, sizeof p, "namcoc68.zip"); snprintf(mcu, mn, "%s", p); }
    return true;
}

/* ================================================================== */
/* NVRAM                                                                */
/* ================================================================== */
static void nvram_path(char *p, size_t n) { path_in_base(p, n, "nvram/luckywld.nv"); }
static void load_nvram(void)
{
    char p[1100]; nvram_path(p, sizeof p);
    FILE *f = fopen(p, "rb"); if (!f) return;
    u8 buf[0x2000];
    if (fread(buf, 1, sizeof buf, f) == sizeof buf) memcpy(machine.nvram, buf, sizeof buf);
    fclose(f);
}
static void save_nvram(void)
{
    char d[1100]; path_in_base(d, sizeof d, "nvram");
#ifdef _WIN32
    CreateDirectoryA(d, NULL);
#else
    char cmd[1200]; snprintf(cmd, sizeof cmd, "mkdir -p '%s'", d); if (system(cmd)) {}
#endif
    char p[1100]; nvram_path(p, sizeof p);
    FILE *f = fopen(p, "wb"); if (!f) return;
    fwrite(machine.nvram, 1, sizeof machine.nvram, f); fclose(f);
}

/* ================================================================== */
/* save states (states/slotN.lws)                                       */
/* ================================================================== */
static void make_dir(const char *name)
{
    char d[1100]; path_in_base(d, sizeof d, name);
#ifdef _WIN32
    CreateDirectoryA(d, NULL);
#else
    char cmd[1200]; snprintf(cmd, sizeof cmd, "mkdir -p '%s'", d); if (system(cmd)) {}
#endif
}
static void state_path(char *p, size_t n, int slot, bool tmp)
{
    char name[64]; snprintf(name, sizeof name, "states/slot%d.lws%s", slot, tmp ? ".tmp" : "");
    path_in_base(p, n, name);
}
static bool state_exists(int slot) { char p[1100]; state_path(p, sizeof p, slot, false); FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static bool new_frame; static int steps;       /* steps: frames to run even if the game is paused */
static void save_state(void)
{
    u8 *buf; size_t len;
    if (!lw_state_save(&machine, &buf, &len)) { osd("Could not save state"); return; }
    make_dir("states");
    char p[1100], t[1100]; state_path(p, sizeof p, cfg.state_slot, false); state_path(t, sizeof t, cfg.state_slot, true);
    FILE *f = fopen(t, "wb");
    bool ok = f && fwrite(buf, 1, len, f) == len;
    if (f) ok = (fclose(f) == 0) && ok;
    free(buf);
    if (ok) {
#ifdef _WIN32
        ok = MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING) != 0;
#else
        ok = rename(t, p) == 0;
#endif
    }
    if (ok) osd("Saved state to slot %d", cfg.state_slot); else { remove(t); osd("Could not write the save state file"); }
}
static void load_state(void)
{
    char p[1100]; state_path(p, sizeof p, cfg.state_slot, false);
    FILE *f = fopen(p, "rb");
    if (!f) { osd("Slot %d is empty", cfg.state_slot); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    u8 *buf = n > 0 ? malloc((size_t)n) : NULL;
    bool ok = buf && fread(buf, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    if (ok) ok = lw_state_load(&machine, buf, (size_t)n);
    free(buf);
    if (ok) { ctl.fp_phase = 0; new_frame = true; steps = lw_video_margin() ? 2 : 1; osd("Loaded state from slot %d", cfg.state_slot); }
    else osd("Slot %d is from a different version and can't be loaded", cfg.state_slot);
}
static void next_slot(int dir)
{
    cfg.state_slot = (cfg.state_slot - 1 + 9 + dir) % 9 + 1;
    osd("State slot %d%s", cfg.state_slot, state_exists(cfg.state_slot) ? "" : " (empty)");
}

/* ================================================================== */
/* video helpers                                                        */
/* ================================================================== */
static int shader;                  /* the one in use.  0 = Off, also while the one in the settings does not work */
static bool shader_failed;
static Uint32 shader_due;           /* when to load the one picked in the menu: not while the player is still going through the list.  Or after a restart of the driver */
static Uint32 shader_began;         /* when it was loaded in this OpenGL, or 0 */

/* After a restart of the graphics driver everything comes back one by one: first the bare picture, then the shader, and HDR last.  So if one of them
   makes the driver restart once more as soon as it is back, it is clear which one */
#define SHADER_BACK 2500            /* ms */
#define HDR_BACK 6000
static Uint32 gl_back;              /* when OpenGL came back, or 0 */
static bool just_back(Uint32 ms) { return gl_back && SDL_GetTicks() - gl_back < ms; }

static void use_shader(void)
{
    if (use_gl && (!glctx || lwgl_lost() || just_back(SHADER_BACK))) return;        /* shader_due has it done later: gl_again */
    int i = shd_find(cfg.shader); bool ok = shd_load(i, cfg.screen_curve);
    shader_due = 0; shader_began = SDL_GetTicks();
    shader = ok ? i : 0; shader_failed = !ok && !(use_gl && lwgl_lost());       /* if OpenGL was lost meanwhile, the shader did nothing wrong */
}

/* it does not stay in the settings */
static void shader_off(const char *why)
{
    osd("Shader is Off: %s", why); osd_until += 5000;
    snprintf(cfg.shader, sizeof cfg.shader, "off"); shader_failed = false; shader = 0;
    save_settings();
}
static void drop_failed_shader(void) { if (shader_failed) shader_off(shd_problem()); }

static int own_scale(void) { return cfg.internal_scale > 0 ? cfg.internal_scale : auto_scale; }
static bool shader_hd(void) { return cfg.shader_picture && !shd_arcade_only(shader); }
/* a shader gets 224 lines: the game's own, or ten times as many, which shader.c puts together again */
static int effective_scale(void) { return !shader ? own_scale() : shader_hd() ? SHD_HD_SCALE : 1; }

static void update_auto_scale(void)
{
    int w, h; out_size(&w, &h);
    int s = (h + LW_VIS_H - 1) / LW_VIS_H;        /* enough lines to cover the window */
    if (s < 2) s = 2;
    if (s > 10) s = 10;
    auto_scale = s;
}

/* 16:9 or not.  Two frames later the sides are complete, also when the game is paused or the menu is open */
static void sync_wide(void)
{
    if ((lw_video_margin() != 0) == (cfg.aspect == 3)) return;
    lw_video_set_wide(cfg.aspect == 3); steps = 2;
}

/* The scale follows the shader.  The CPU renderer has nothing to show then until it has drawn a frame */
static void sync_scale(void)
{
    int s = effective_scale();
    if (lw_video_scale() == s) return;
    lw_video_set_scale(s); if (!lw_video_gpu() && !steps) steps = 1;
}

static void ensure_texture(void)
{
    sync_scale();
    sync_wide();
    if (use_gl) return;
    int w, h; lw_video_frame(&w, &h);
    if (tex && w == tex_w && h == tex_h) return;
    if (tex) SDL_DestroyTexture(tex);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    tex_w = w; tex_h = h;
}

static void make_font_texture(void)
{
    int gw = 9, gh = 16;
    u32 *px = calloc(95 * gw * gh, 4);
    for (int c = 0; c < 95; c++)
        for (int y = 0; y < gh; y++)
            for (int x = 0; x < gw; x++)
                if (font9x16[c][y] & (1 << (8 - x))) px[y * 95 * gw + c * gw + x] = 0xffffffff;
    font_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 95 * gw, gh);
    SDL_UpdateTexture(font_tex, NULL, px, 95 * gw * 4);
    SDL_SetTextureBlendMode(font_tex, SDL_BLENDMODE_BLEND);
    free(px);
}

static void draw_text_sdl(int x, int y, int scale, u32 rgb, const char *s)
{
    SDL_SetTextureColorMod(font_tex, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    for (; *s; s++) {
        int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?';
        SDL_Rect src = { (c - 32) * 9, 0, 9, 16 }, dst = { x, y, 9 * scale, 16 * scale };
        SDL_RenderCopy(ren, font_tex, &src, &dst);
        x += 9 * scale;
    }
}

static void draw_text(int x, int y, int scale, u32 rgb, const char *s)
{
    if (use_gl) glp_text(x, y, scale, rgb, s); else draw_text_sdl(x, y, scale, rgb, s);
}
static void fill_rect(int x, int y, int w, int h, u32 argb)
{
    if (use_gl) { glp_fill(x, y, w, h, argb); return; }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, (argb >> 16) & 255, (argb >> 8) & 255, argb & 255, argb >> 24);
    SDL_Rect r = { x, y, w, h }; SDL_RenderFillRect(ren, &r);
}
static void outline_rect(int x, int y, int w, int h, u32 argb)
{
    if (use_gl) { glp_rect_outline(x, y, w, h, argb); return; }
    SDL_SetRenderDrawColor(ren, (argb >> 16) & 255, (argb >> 8) & 255, argb & 255, argb >> 24);
    SDL_Rect r = { x, y, w, h }; SDL_RenderDrawRect(ren, &r);
}

static void compute_game_rect(void)
{
    int w, h; out_size(&w, &h);
    int bx = 0, by = 0;
    if (cfg.sinden_border > 0) {
        int b = (int)(h * cfg.sinden_border / 1000.0 + 0.5); if (b < 2) b = 2;
        bx = by = b;
    }
    int aw = w - 2 * bx, ah = h - 2 * by;
    double ar = cfg.aspect == 0 ? 4.0 / 3.0 : cfg.aspect == 1 ? (double)LW_VIS_W / LW_VIS_H : cfg.aspect == 3 ? 16.0 / 9.0 : (double)aw / ah;
    int gw = aw, gh = (int)(aw / ar + 0.5);
    if (gh > ah) { gh = ah; gw = (int)(ah * ar + 0.5); }
    game_rect.x = (w - gw) / 2; game_rect.y = (h - gh) / 2; game_rect.w = gw; game_rect.h = gh;
}

/* OpenGL with all that is in it.  While HDR is on, it has to outlive a restart of the graphics driver: then it must be made so that
   it can tell, or the driver ends the game.  Without HDR nothing is different from what it was before there was HDR */
static bool gl_tells, gl_cut;       /* gl_cut: that may have made the graphics driver restart.  It was there, but did not work, or it took too long */
static bool gl_start(bool tell)
{
    static bool can_tell; Uint32 began = SDL_GetTicks();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION, tell ? SDL_GL_CONTEXT_RESET_LOSE_CONTEXT : SDL_GL_CONTEXT_RESET_NO_NOTIFICATION);
    glctx = SDL_GL_CreateContext(win); gl_tells = tell;
    if (glctx && tell) can_tell = true;
    gl_cut = SDL_GetTicks() - began > 1500;         /* Windows gives a graphics card that hangs two seconds */
    if (!glctx && tell && !can_tell && !(gl_cut && use_gl)) { SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION, SDL_GL_CONTEXT_RESET_NO_NOTIFICATION); glctx = SDL_GL_CreateContext(win); }
    if (!glctx || !lwgl_load(SDL_GL_GetProcAddress, tell) || !glp_init()) {
        if (glctx) { gl_cut = true; SDL_GL_DeleteContext(glctx); }
        glctx = NULL; return false;
    }
    SDL_GL_SetSwapInterval(cfg.vsync ? 1 : 0);
    gpu_ok = lw_gpu_init(&roms) != 0;
    if (!gpu_ok) fprintf(stderr, "GPU renderer unavailable: %s\n", lw_gpu_error());
    hdr_init(base_dir, SDL_GL_GetProcAddress);
    return true;
}

/* The last times that OpenGL was lost: by a restart of the graphics driver (RESTART), or so soon after it was back that the same restart may have
   taken it, or another one (AT_ONCE), or while it was made (NOT_MADE).  After the last two the game waits longer each time before it makes it again */
enum { RESTART = 1, AT_ONCE = 2, NOT_MADE = 4 };
static struct { Uint32 at; int how; } loss[32]; static unsigned losses;
static int at_once;                 /* how often in a row */
static Uint32 gl_wait;              /* until then, or 0 */
static int lost(int how, Uint32 seconds)        /* how often within that time */
{
    Uint32 now = SDL_GetTicks(); int k = 0;
    for (unsigned i = 0; i < losses && i < 32; i++) k += (loss[i].how & how) && now - loss[i].at < seconds * 1000;
    return k;
}
static void gl_lost(int how)
{
    static int row;
    loss[losses % 32].at = SDL_GetTicks(); loss[losses++ % 32].how = how;
    if (how == RESTART) { row = at_once = 0; return; }
    row++; at_once += how == AT_ONCE;
    gl_wait = (SDL_GetTicks() + (row < 2 ? 2000 : row < 3 ? 20000 : 40000)) | 1;
}

/* OpenGL once more, when HDR is turned on in the menu or after a restart of the graphics driver (gone).  If it is not there yet, the main loop
   tries again */
static void gl_again(bool gone)
{
    static bool restarted; if (gone) restarted = true;
    if (glctx) {
        if (!gone) hdr_close();
        shd_lost(gone); SDL_GL_DeleteContext(glctx); glctx = NULL;
    }
    gpu_tex = cpu_tex = 0; shader = 0; shader_began = 0;
    if (gl_wait && !SDL_TICKS_PASSED(SDL_GetTicks(), gl_wait)) return;
    gl_wait = 0;
    if (lost(RESTART | AT_ONCE | NOT_MADE, 60) > 4) return;             /* see driver_restarted */
    if (!gl_start(true)) { if (gl_cut) gl_lost(NOT_MADE); return; }        /* so that it tells, also if HDR is Off by now: the same restart may take this one away too */
    lw_video_set_gpu(cfg.renderer == 0 && gpu_ok);
    if (restarted) { restarted = false; gl_back = SDL_GetTicks(); shader_due = gl_back + SHADER_BACK; }
    else use_shader();
}

static void *window_handle(void)
{
#ifdef _WIN32
    SDL_SysWMinfo info; SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(win, &info)) return info.info.win.window;
#endif
    return NULL;
}

/* in nits.  Below the lowest value of the list is not believed: now and then Windows says far too little */
static int hdr_peak(void)
{
    int can = hdr_screen_peak();
    return cfg.hdr_peak ? cfg.hdr_peak : !can || can > 1000 ? 1000 : can < peaks[1] ? peaks[1] : can;
}

/* onto the disk, and not only into Windows' memory: after a restart of the driver the PC may crash next, and the file would be empty then */
static void keep_on_disk(const char *path)
{
#ifdef _WIN32
    HANDLE f = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) { FlushFileBuffers(f); CloseHandle(f); }
#else
    (void)path;
#endif
}

/* While HDR is on, the game outlives a restart of the graphics driver.  But Windows ends in a blue screen after more than five within a minute, and
   the game must never be the reason for that.  So the one to blame is turned off: a shader that had just begun, or HDR if it had just begun twice
   in a row (hdr_lost).  After the third restart within ten minutes both are off, and the fourth one ends the game, as the driver itself does
   without HDR.  It ends as well if not even the bare picture lasts, three times in a row, or if OpenGL is lost five times within a minute.  If
   the fifth time was while it was made, the game waits until the minute is over (gl_again) */
static void driver_restarted(void)
{
    bool shader_new = shader_began && SDL_GetTicks() - shader_began < 10000;
    gl_lost(just_back(2000) ? AT_ONCE : RESTART);       /* Windows gives a graphics card that hangs two seconds.  So before that it may be the same restart */
    char p[1100]; nvram_path(p, sizeof p); save_nvram(); keep_on_disk(p);       /* who knows whether the driver lets the game go on */
    bool end = lost(RESTART, 600) > 3 || at_once > 2 || lost(RESTART | AT_ONCE | NOT_MADE, 60) > 4;
    bool both = end || lost(RESTART, 600) > 2, hdr_new = hdr_lost(both);
    if (strcmp(cfg.shader, "off") && (both || (shader_new && !hdr_new))) {
        char why[120]; int i = shd_find(cfg.shader);
        snprintf(why, sizeof why, "%.40s made the graphics driver restart", i > 0 ? shd_name(i) : "it");
        shader_off(both ? "the graphics driver was restarted too often" : why);
    }
    path_in_base(p, sizeof p, "LuckyWild.ini"); keep_on_disk(p);
    if (end) {
        error_box("The graphics driver was restarted too often.\n\nThe game ends now, before Windows has to. Settings and high scores are saved.\nPlease wait a minute before you start it again.");
        quit = true;
    }
    if (quit) return;
    for (int i = 0; i < 30 && lwgl_resetting(); i++) SDL_Delay(100);        /* until it is over */
    gl_again(true);
}

/* in every turn of the main loop: HDR begins and ends here */
static void sync_hdr(void)
{
    static Uint32 last;
    bool want = cfg.hdr != HDR_OFF, was = hdr_on;
    if (use_gl && want && !gl_tells) gl_again(false);
    hdr_on = use_gl && (!glctx || (want && just_back(HDR_BACK))) ? false : hdr_update(use_gl ? window_handle() : NULL, want);
    /* asked also after HDR was turned off again: this OpenGL stays, and the driver does not end the game then */
    if (glctx && gl_tells && ((was && !hdr_on) || lwgl_known_lost() || SDL_GetTicks() - last > 500)) { last = SDL_GetTicks(); if (lwgl_lost() | hdr_card_gone()) driver_restarted(); }
}

static void window_size_for_scale(int s, int *w, int *h)
{
    *h = LW_VIS_H * s;
    *w = cfg.aspect == 1 ? LW_VIS_W * s : cfg.aspect == 3 ? (*h * 16 + 8) / 9 : (*h * 4 + 2) / 3;
}

static void set_fullscreen(int on)
{
    cfg.fullscreen = on;
    SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!on) {
        int w, h; window_size_for_scale(cfg.window_scale, &w, &h);
        SDL_SetWindowSize(win, w, h);
        SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
}

static void apply_cursor(void)
{
    bool show = cfg.show_cursor || menu_open;
    SDL_ShowCursor(show ? SDL_ENABLE : SDL_DISABLE);
}

/* ================================================================== */
/* menu                                                                 */
/* ================================================================== */
enum { M_RENDER, M_CORE, M_RES, M_FULL, M_WIN, M_ASPECT, M_SMOOTH, M_SHADER, M_SHPIC, M_CURVE, M_HDR, M_HDRPEAK, M_HDRPAPER, M_HDRCONTRAST, M_HDRWIDE, M_VSYNC, M_SPEED, M_FPS, M_VOL, M_MUTE, M_PAUSE,
       M_GUNMODE, M_BORDER, M_CURSOR, M_CROSSHAIR, M_ASSIGN, M_AIM, M_AIMSPD, M_PADMAP, M_RUMBLE, M_WHEEL, M_WHEELSENS, M_FFB, M_STEER, M_FREEPLAY, M_DRUGS, M_SLOT, M_SAVE, M_LOAD, M_TEST, M_RESET, M_QUIT, M_COUNT };
static int menu_sel;
static bool in_menu(int i) { return cfg.hdr || i < M_HDRPEAK || i > M_HDRWIDE; }
static void menu_move(int dir) { do menu_sel = (menu_sel + M_COUNT + dir) % M_COUNT; while (!in_menu(menu_sel)); }

static void menu_label(int i, char *out, size_t n)
{
    int s = own_scale(), sh = shd_find(cfg.shader); const char *off = shader ? ", when Shader is Off" : "";
    switch (i) {
    case M_RENDER: snprintf(out, n, "Renderer              %s", cfg.renderer == 0 ? (gpu_ok ? "GPU (OpenGL)" : "GPU (not available)") : "CPU"); break;
    case M_CORE: snprintf(out, n, "68000 code            %s", !lw_recomp_available() ? "Interpreted (not in this build)" : lw_recomp_enabled ? "Recompiled (native C)" : "Interpreted (Musashi)"); break;
    case M_SPEED: snprintf(out, n, "Game speed            %s", cfg.game_speed ? "Exact arcade (60.61 Hz)" : "Match display (smooth)"); break;
    case M_RES:
        if (cfg.internal_scale == 0) snprintf(out, n, "Internal resolution   Auto (%dx = %dx%d)%s", s, (LW_VIS_W + 2 * lw_video_margin()) * s, LW_VIS_H * s, off);
        else snprintf(out, n, "Internal resolution   %dx = %dx%d%s", s, (LW_VIS_W + 2 * lw_video_margin()) * s, LW_VIS_H * s, off);
        break;
    case M_FULL: snprintf(out, n, "Fullscreen            %s", cfg.fullscreen ? "On (borderless)" : "Off"); break;
    case M_WIN: { int w, h; window_size_for_scale(cfg.window_scale, &w, &h); snprintf(out, n, "Window size           %dx%d", w, h); break; }
    case M_ASPECT: snprintf(out, n, "Aspect ratio          %s", cfg.aspect == 0 ? "4:3 (arcade monitor)" : cfg.aspect == 1 ? "Square pixels" : cfg.aspect == 2 ? "Stretch to fill" : "16:9 widescreen"); break;
    case M_SMOOTH: snprintf(out, n, "Final scaling         %s%s", cfg.smooth ? "Smooth" : "Sharp (nearest)", off); break;
    case M_SHADER: snprintf(out, n, "Shader                %.*s%s", shader_failed ? 24 : 40, sh < 0 ? cfg.shader : shd_name(sh), shader_failed ? " (does not work)" : shd_moves(sh) ? " (not for light guns)" : ""); break;
    case M_SHPIC: { int w = LW_VIS_W + 2 * lw_video_margin(); bool hd = cfg.shader_picture && !shd_arcade_only(sh);
        snprintf(out, n, "Shader picture        %s (%dx%d)%s", hd ? "HD" : "Arcade", hd ? w * SHD_HD_SCALE / 2 : w, LW_VIS_H, shd_arcade_only(sh) ? ", always with this shader" : ""); break; }
    case M_CURVE: if (shd_own(sh)) snprintf(out, n, "Screen curve          As in your own preset (light guns: flat)");
        else snprintf(out, n, "Screen curve          %s (%s)", cfg.screen_curve ? "On" : "Off", sh > 0 && !shd_has_curve(sh) ? "this shader has none" : cfg.screen_curve ? "not for light guns" : "On: not for light guns"); break;
    case M_HDR: { static const char *c[3] = { "Off", "Subtle", "Strong" }, *why[4] = { "", " (off in Windows)", " (not on this screen)", " (does not work)" };
        snprintf(out, n, "HDR                   %s%s", c[cfg.hdr], why[hdr_state()]); break; }
    case M_HDRPEAK: snprintf(out, n, cfg.hdr_peak ? "HDR peak brightness   %d nits" : "HDR peak brightness   Auto (%d nits)", hdr_peak()); break;
    case M_HDRPAPER: snprintf(out, n, "HDR paper white       %d nits", cfg.hdr_paper); break;
    case M_HDRCONTRAST: snprintf(out, n, "HDR contrast          %d", cfg.hdr_contrast); break;
    case M_HDRWIDE: snprintf(out, n, "HDR wide colours      %s", cfg.hdr_wide ? "On" : "Off"); break;
    case M_VSYNC: { static const char *c[6] = { "VSync (monitor rate)", "60 fps", "120 fps", "144 fps", "Unlimited", "Game rate (G-Sync / FreeSync)" };
        snprintf(out, n, "Display frame rate    %s", c[cfg.fps_cap % 6]); break; }
    case M_CROSSHAIR: snprintf(out, n, "Crosshairs            %s", cfg.hide_crosshair ? "Hidden (light gun)" : "Shown"); break;
    case M_PADMAP: { char f2[22]; pad_map_describe(PA_FIRE, f2, sizeof f2);      /* the line has room for 64 characters */
        snprintf(out, n, "Controller buttons    Fire: %s  (Enter remap)", f2); break; }
    case M_RUMBLE: snprintf(out, n, "Controller rumble     %s", dcfg.rumble == 0 ? "Off" : dcfg.rumble == 1 ? "Light" : "Strong"); break;
    case M_FFB: snprintf(out, n, "Wheel force feedback  %s", dcfg.wheel_ffb == 0 ? "Off" : dcfg.wheel_ffb == 1 ? "Light" : dcfg.wheel_ffb == 2 ? "Medium" : "Strong"); break;
    case M_FPS: snprintf(out, n, "Show FPS              %s", cfg.show_fps ? "On" : "Off"); break;
    case M_VOL: snprintf(out, n, "Volume                %d%%", cfg.volume); break;
    case M_MUTE: snprintf(out, n, "Mute when unfocused   %s", cfg.mute_unfocused ? "On" : "Off"); break;
    case M_PAUSE: snprintf(out, n, "Pause when unfocused  %s", cfg.pause_unfocused ? "On" : "Off"); break;
    case M_GUNMODE: snprintf(out, n, "Gun mode              %s", cfg.gun_mode ? "Two Sinden guns" : "Mouse / one Sinden gun"); break;
    case M_BORDER: snprintf(out, n, "Sinden border         %s", cfg.sinden_border ? (cfg.sinden_border <= 10 ? "Thin" : cfg.sinden_border <= 20 ? "Medium" : "Thick") : "Off"); break;
    case M_CURSOR: snprintf(out, n, "Windows cursor        %s", cfg.show_cursor ? "Shown" : "Hidden"); break;
#ifdef _WIN32
    case M_ASSIGN: snprintf(out, n, "Re-assign Sinden guns (%d found)", rawgun_count()); break;
#else
    case M_ASSIGN: snprintf(out, n, "Re-assign Sinden guns"); break;
#endif
    case M_AIM: snprintf(out, n, "Controller aiming     %s", dcfg.aim_mode ? "Stick position = crosshair" : "Stick moves crosshair"); break;
    case M_AIMSPD: snprintf(out, n, "Controller aim speed  %.2f", dcfg.aim_speed); break;
    case M_WHEEL: if (dcfg.wheel_guid[0]) snprintf(out, n, "Racing wheel          %.30s%s  (Enter: set up again, Left: remove)", dcfg.wheel_name, dev_wheel_connected() ? "" : " - not connected");
                  else snprintf(out, n, "Racing wheel          Not set up  (Enter: set up)"); break;
    case M_WHEELSENS: snprintf(out, n, "Wheel sensitivity     %.2f", dcfg.wheel_sens); break;
    case M_STEER: snprintf(out, n, "Keyboard steering     %.1f", cfg.steer_speed); break;
    case M_DRUGS: snprintf(out, n, "\"Winners Don't Use Drugs\" %s", cfg.drugs_message ? "Shown" : "Hidden"); break;
    case M_FREEPLAY: snprintf(out, n, "Free play             %s", cfg.free_play ? "On (just press Start)" : "Off (insert coins)"); break;
    case M_SLOT: snprintf(out, n, "Save state slot       %d%s", cfg.state_slot, state_exists(cfg.state_slot) ? "" : " (empty)"); break;
    case M_SAVE: snprintf(out, n, "Save state            (F5)"); break;
    case M_LOAD: snprintf(out, n, "Load state            (F7)"); break;
    case M_TEST: snprintf(out, n, "Service / test mode   %s", ctl.test_mode ? "On" : "Off"); break;
    case M_RESET: snprintf(out, n, "Reset game"); break;
    case M_QUIT: snprintf(out, n, "Quit"); break;
    }
}

static void game_reset(void)
{
    lw_machine_reset(&machine);
    osd("Game reset");
}

static void open_menu(void)
{
    menu_open = true; apply_cursor();
    shd_scan();                                 /* a preset may have come or gone */
    if (shader && (shader = shd_find(cfg.shader)) < 0) use_shader();
}
static void close_menu(void)
{
    menu_open = false; apply_cursor();
    if (shader_due) use_shader();
    drop_failed_shader();
}

static void menu_change(int i, int dir)
{
    switch (i) {
    case M_RENDER: cfg.renderer = !cfg.renderer; lw_video_set_gpu(cfg.renderer == 0 && gpu_ok); if (!steps) steps = 1; break;      /* the other one has no picture yet */
    case M_SPEED: cfg.game_speed = !cfg.game_speed; break;
    case M_CORE: lw_recomp_enabled = !lw_recomp_enabled; osd("68000 code: %s", lw_recomp_enabled ? "recompiled" : "interpreted"); break;
    case M_RES: cfg.internal_scale += dir; if (cfg.internal_scale < 0) cfg.internal_scale = 10; if (cfg.internal_scale > 10) cfg.internal_scale = 0; break;
    case M_FULL: set_fullscreen(!cfg.fullscreen); break;
    case M_WIN: cfg.window_scale += dir; if (cfg.window_scale < 1) cfg.window_scale = 1; if (cfg.window_scale > 9) cfg.window_scale = 9; if (!cfg.fullscreen) set_fullscreen(0); break;
    case M_ASPECT: cfg.aspect = (cfg.aspect + 4 + dir) % 4; break;
    case M_SMOOTH: cfg.smooth = !cfg.smooth; break;
    case M_SHADER: { int k = shd_count(), at = shd_find(cfg.shader); snprintf(cfg.shader, sizeof cfg.shader, "%s", shd_id(((at < 0 ? 0 : at) + k + dir) % k));
        shader_failed = false; shader_due = SDL_GetTicks() + 200; shader_began = 0; break; }
    case M_SHPIC: cfg.shader_picture = !cfg.shader_picture; break;
    case M_CURVE: if (!shd_own(shd_find(cfg.shader))) { cfg.screen_curve = !cfg.screen_curve; use_shader(); } break;
    case M_HDR: cfg.hdr = (cfg.hdr + 3 + dir) % 3; break;
    case M_HDRPEAK: cfg.hdr_peak = from_list(peaks, PEAKS, cfg.hdr_peak, dir); break;
    case M_HDRPAPER: cfg.hdr_paper = from_list(papers, PAPERS, cfg.hdr_paper, dir); break;
    case M_HDRCONTRAST: cfg.hdr_contrast = (cfg.hdr_contrast + 11 + dir) % 11; break;
    case M_HDRWIDE: cfg.hdr_wide = !cfg.hdr_wide; break;
    case M_VSYNC: cfg.fps_cap = (cfg.fps_cap + 6 + dir) % 6; cfg.vsync = want_vsync();
        if (use_gl) SDL_GL_SetSwapInterval(cfg.vsync); else SDL_RenderSetVSync(ren, cfg.vsync); break;
    case M_FPS: cfg.show_fps = !cfg.show_fps; break;
    case M_CROSSHAIR: cfg.hide_crosshair = !cfg.hide_crosshair; lw_hide_crosshair = cfg.hide_crosshair; break;
    case M_PADMAP: if (dir < 0) { map_reset_defaults(); osd("Controller buttons back to defaults"); }
                   else { map_start(); if (map_active()) close_menu(); else osd("No controller connected"); } break;
    case M_RUMBLE: dcfg.rumble = (dcfg.rumble + 3 + dir) % 3; break;
    case M_FFB: dcfg.wheel_ffb = (dcfg.wheel_ffb + 4 + dir) % 4; break;
    case M_VOL: cfg.volume += dir * 10; if (cfg.volume < 0) cfg.volume = 0; if (cfg.volume > 100) cfg.volume = 100; break;
    case M_MUTE: cfg.mute_unfocused = !cfg.mute_unfocused; break;
    case M_PAUSE: cfg.pause_unfocused = !cfg.pause_unfocused; break;
    case M_GUNMODE: cfg.gun_mode = !cfg.gun_mode; break;
    case M_BORDER: { static const int steps[4] = { 0, 10, 20, 35 }; int k = 0; for (int j = 0; j < 4; j++) if (steps[j] == cfg.sinden_border) k = j;
        k = (k + 4 + dir) % 4; cfg.sinden_border = steps[k]; break; }
    case M_CURSOR: cfg.show_cursor = !cfg.show_cursor; break;
#ifdef _WIN32
    case M_ASSIGN: rawgun_reset_assignments(); osd("Pull the trigger on Lucky's gun first, then Wild's"); break;
#endif
    case M_AIM: dcfg.aim_mode = !dcfg.aim_mode; break;
    case M_AIMSPD: dcfg.aim_speed += dir * 0.25; if (dcfg.aim_speed < 0.25) dcfg.aim_speed = 0.25; if (dcfg.aim_speed > 3) dcfg.aim_speed = 3; break;
    case M_WHEEL: if (dir < 0) { wiz_clear(); osd("Racing wheel setup removed"); } else { close_menu(); wiz_start(); } break;
    case M_WHEELSENS: dcfg.wheel_sens += dir * 0.25; if (dcfg.wheel_sens < 0.5) dcfg.wheel_sens = 0.5; if (dcfg.wheel_sens > 4) dcfg.wheel_sens = 4; break;
    case M_STEER: cfg.steer_speed += dir * 0.5; if (cfg.steer_speed < 1) cfg.steer_speed = 1; if (cfg.steer_speed > 8) cfg.steer_speed = 8; break;
    case M_DRUGS: cfg.drugs_message = !cfg.drugs_message; break;
    case M_FREEPLAY: cfg.free_play = !cfg.free_play; break;
    case M_SLOT: cfg.state_slot = (cfg.state_slot - 1 + 9 + dir) % 9 + 1; break;
    case M_SAVE: save_state(); close_menu(); break;
    case M_LOAD: load_state(); close_menu(); break;
    case M_TEST: ctl.test_mode = !ctl.test_mode; break;
    case M_RESET: game_reset(); close_menu(); break;
    case M_QUIT: quit = true; break;
    }
    save_settings();
}

/* The black behind menu and text, a little see-through.  In HDR less so: something at the peak must not shine through it more than white does in SDR */
static u32 behind_text(u32 alpha)
{
    double white = cfg.hdr_paper < hdr_peak() ? (double)cfg.hdr_paper / hdr_peak() : 1;
    return (hdr_on ? 255 - (u32)((255 - alpha) * pow(white, 1 / 2.2)) : alpha) << 24;
}

/* one line about the HDR option that is selected, or what is wrong with HDR */
static bool about_hdr(char *out, size_t n)
{
    static const char *look[3] = { "HDR Off: the picture as ever", "HDR: only the brightest things get brighter than white", "HDR: explosions and other bright things get much brighter" };
    if (menu_sel < M_HDR || menu_sel > M_HDRWIDE) return false;
    if (hdr_state() != HDR_FINE) { snprintf(out, n, "%s", hdr_problem()); return true; }
    if (cfg.hdr && use_gl && just_back(HDR_BACK)) { snprintf(out, n, "The graphics driver was restarted.  HDR comes back by itself"); return true; }
    switch (menu_sel) {
    case M_HDR: snprintf(out, n, "%s", look[cfg.hdr]); break;
    case M_HDRPEAK: snprintf(out, n, hdr_screen_peak() ? "The brightest your screen can show.  It says %d nits" : "The brightest your screen can show", hdr_screen_peak()); break;
    case M_HDRPAPER: snprintf(out, n, "How bright white is, and with it the whole picture"); break;
    case M_HDRCONTRAST: snprintf(out, n, "More makes the dark parts darker.  5 is normal"); break;
    default: snprintf(out, n, "On: stronger colours than the game had (P3)"); break;
    }
    return true;
}

static void draw_menu(void)
{
    int w, h; out_size(&w, &h);
    int list[M_COUNT], count = 0, sel = 0;
    for (int i = 0; i < M_COUNT; i++) if (in_menu(i)) { if (i == menu_sel) sel = count; list[count++] = i; }
    /* largest text size that fits; scroll the list if even the smallest does not */
    int sc = 3;
    while (sc > 1 && ((count + 5) * 17 * sc > h * 0.94 || 64 * 9 * sc > w * 0.96)) sc--;
    int lh = 17 * sc, mw = 64 * 9 * sc;
    if (mw > w - 8) mw = w - 8;
    int rows = count;
    int max_rows = (int)(h * 0.94) / lh - 5;
    if (max_rows < 3) max_rows = 3;
    if (rows > max_rows) rows = max_rows;
    static int first;
    if (sel < first) first = sel;
    if (sel >= first + rows) first = sel - rows + 1;
    if (first > count - rows) first = count - rows;
    if (first < 0) first = 0;
    int mh = (rows + 5) * lh;
    int x0 = (w - mw) / 2, y0 = (h - mh) / 2;
    fill_rect(x0 - 12 * sc, y0 - 8 * sc, mw + 24 * sc, mh + 16 * sc, behind_text(0xd7));
    outline_rect(x0 - 12 * sc, y0 - 8 * sc, mw + 24 * sc, mh + 16 * sc, 0xffffc828);
    draw_text(x0, y0, sc, 0xffc828, "LUCKY & WILD  -  OPTIONS");
    for (int r = 0; r < rows; r++) {
        int i = list[first + r];
        char lab[160]; menu_label(i, lab, sizeof lab);
        int y = y0 + (r + 2) * lh;
        if (i == menu_sel) fill_rect(x0 - 4 * sc, y - 1 * sc, mw + 8 * sc, lh, 0x46ffc828);
        draw_text(x0, y, sc, i == menu_sel ? 0xffffff : 0xb8b8b8, lab);
    }
    if (first > 0) draw_text(x0 + mw - 9 * sc, y0 + 1 * lh, sc, 0xffc828, "^");
    if (first + rows < count) draw_text(x0 + mw - 9 * sc, y0 + (rows + 2) * lh, sc, 0xffc828, "v");
    int sh = shd_find(cfg.shader), room = mw / (9 * sc); char about[260];      /* the shader, in one line, or HDR */
    bool hdr = about_hdr(about, sizeof about), bad = hdr ? hdr_state() != HDR_FINE : shader_failed;
    if (hdr) {}
    else if (shader_failed) snprintf(about, sizeof about, "%s", shd_problem());
    else snprintf(about, sizeof about, "%s: %s", sh > 0 ? shd_name(sh) : "Shader Off", shd_about(sh));
    if (room < (int)sizeof about) about[room] = 0;
    draw_text(x0, y0 + (rows + 2) * lh + 4 * sc, sc, bad ? 0xff8866 : 0xffffaa, about);
    draw_text(x0, y0 + (rows + 3) * lh + 4 * sc, sc, 0x88aaff, "Up/Down select   Left/Right change   F1/Esc close");
}

/* ================================================================== */
/* audio                                                                */
/* ================================================================== */
static SDL_AudioDeviceID audio_dev;
static double audio_ratio = 1.0;

static void audio_open(void)
{
    SDL_AudioSpec want = { 0 }, have;
    want.freq = 48000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512;
    audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (audio_dev) SDL_PauseAudioDevice(audio_dev, 0);
}

static double frame_interval_est = 1.0 / LW_FPS;   /* real seconds per emulated frame */
static double queue_ema = -1;

static void audio_push(bool catching_up)
{
    if (!audio_dev) { s16 tmp[4096 * 2]; while (lw_sound_pull(tmp, 4096) > 0) {} return; }
    static s16 buf[8192 * 2];
    double target = 48000.0 * 0.06;                     /* ~60 ms of audio queued */
    int n = lw_sound_buffered();
    if (n > 0 && n < target && !catching_up && !SDL_GetQueuedAudioSize(audio_dev)) {
        /* At the start, after a pause or after a long stop there is nothing left.  Silence comes first then, or every
           picture that is a little late would leave a gap until the correction below has filled the queue */
        memset(buf, 0, sizeof buf); SDL_QueueAudio(audio_dev, buf, (Uint32)(target - n) * 4); queue_ema = -1;
    }
    while ((n = lw_sound_pull(buf, 8192)) > 0) SDL_QueueAudio(audio_dev, buf, (Uint32)(n * 4));
    /* The game's audio is generated at a constant rate that matches how fast frames are
       really shown; only a very slow, tiny correction absorbs clock drift so the pitch
       never wobbles. */
    double queued = SDL_GetQueuedAudioSize(audio_dev) / 4.0;
    if (queued > 48000.0 * 0.5) { SDL_ClearQueuedAudio(audio_dev); queued = 0; queue_ema = -1; }
    if (queue_ema < 0) queue_ema = queued;
    queue_ema += (queued - queue_ema) * 0.01;
    double err = (target - queue_ema) / target;
    audio_ratio = 1.0 + err * 0.004;
    if (audio_ratio < 0.995) audio_ratio = 0.995;
    if (audio_ratio > 1.005) audio_ratio = 1.005;
    lw_sound_set_frame_samples(48000.0 * frame_interval_est * audio_ratio);
}

/* ================================================================== */
/* input gathering                                                      */
/* ================================================================== */
static bool window_to_native(int wx, int wy, double *nx, double *ny)
{
    int ww, wh, ow, oh;
    SDL_GetWindowSize(win, &ww, &wh);
    out_size(&ow, &oh);
    double px = wx * (double)ow / ww, py = wy * (double)oh / wh;
    int mg = lw_video_margin();
    *nx = (px - game_rect.x) / game_rect.w * (LW_VIS_W + 2 * mg) - mg;
    *ny = (py - game_rect.y) / game_rect.h * LW_VIS_H;
    return *nx >= -mg && *nx < LW_VIS_W + mg && *ny >= 0 && *ny < LW_VIS_H;
}

static double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

static void gather_input(double dt)
{
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    bool blocked = menu_open || wiz_active() || map_active();
    ctl.steer_left = !blocked && action_down(ks, A_STEER_LEFT);
    ctl.steer_right = !blocked && action_down(ks, A_STEER_RIGHT);
    ctl.gas = !blocked && action_down(ks, A_GAS);
    ctl.brake = !blocked && action_down(ks, A_BRAKE);
    ctl.start1 = !blocked && action_down(ks, A_START1);
    ctl.start2 = !blocked && action_down(ks, A_START2);
    ctl.coin1 = !blocked && action_down(ks, A_COIN1);
    ctl.coin2 = !blocked && action_down(ks, A_COIN2);
    ctl.service_coin = !blocked && action_down(ks, A_SERVICE_COIN);
    ctl.steer_speed = cfg.steer_speed;
    ctl.drugs_message = cfg.drugs_message;
    ctl.free_play = cfg.free_play;
    ctl.analog_steer_active = ctl.analog_gas_active = ctl.analog_brake_active = false;

    int ymin, ymax; lw_gun_screen_range(&ymin, &ymax);
    int xmin = lw_wide_on ? -LW_WIDE : 0, xmax = LW_VIS_W - 1 - xmin;     /* 16:9: the guns reach the sides too */

    /* P1 gun: mouse (a single Sinden in mouse mode moves this cursor too) */
    int mx, my; Uint32 mb = SDL_GetMouseState(&mx, &my);
    double nx, ny;
    bool inside = window_to_native(mx, my, &nx, &ny);
    ctl.gun[0].valid = true;
    ctl.gun[0].x = clampd(nx, xmin, xmax);
    ctl.gun[0].y = clampd(ny, ymin, ymax);
    ctl.gun[0].trigger = !blocked && (((mb & SDL_BUTTON_LMASK) && (inside || cfg.fullscreen)) || action_down(ks, A_P1_FIRE));

    { static int lmx = -1, lmy = -1; if (mx != lmx || my != lmy) { if (lmx >= 0) dev_mouse_moved(); lmx = mx; lmy = my; } }
    /* P2 gun: keyboard aiming by default */
    static double p2x = 200, p2y = 120;
    if (!blocked) {
        double sp = 220 * dt;
        if (action_down(ks, A_P2_LEFT)) p2x -= sp;
        if (action_down(ks, A_P2_RIGHT)) p2x += sp;
        if (action_down(ks, A_P2_UP)) p2y -= sp;
        if (action_down(ks, A_P2_DOWN)) p2y += sp;
    }
    p2x = clampd(p2x, xmin, xmax); p2y = clampd(p2y, ymin, ymax);
    ctl.gun[1].valid = true; ctl.gun[1].x = p2x; ctl.gun[1].y = p2y;
    ctl.gun[1].trigger = !blocked && action_down(ks, A_P2_FIRE);

    /* controllers and racing wheel */
    dev_apply(&ctl, dt, blocked || wiz_active(), ymin, ymax);

#ifdef _WIN32
    /* two Sinden guns: each one is its own absolute-positioning device */
    if (cfg.gun_mode == 1) {
        for (int p = 0; p < 2; p++) {
            int sx, sy; bool trig;
            if (rawgun_get(p, &sx, &sy, &trig)) {
                POINT pt = { sx, sy };
                SDL_SysWMinfo info; SDL_VERSION(&info.version);
                if (SDL_GetWindowWMInfo(win, &info)) ScreenToClient(info.info.win.window, &pt);
                double gx, gy;
                window_to_native(pt.x, pt.y, &gx, &gy);
                ctl.gun[p].x = clampd(gx, xmin, xmax);
                ctl.gun[p].y = clampd(gy, ymin, ymax);
                ctl.gun[p].trigger = !blocked && (trig || (p == 1 && action_down(ks, A_P2_FIRE)));
                if (p == 0) ctl.gun[0].trigger = ctl.gun[0].trigger || (!blocked && action_down(ks, A_P1_FIRE));
            }
        }
    }
#endif
}

/* ================================================================== */
/* frame presentation                                                   */
/* ================================================================== */
static void draw_overlays(int h)
{
    int sc = h >= 1400 ? 3 : h >= 800 ? 2 : 1;
    if (menu_open) draw_menu();
    if (wiz_active()) {
        const char *ln[8]; char bufs[6][160]; int n = wiz_lines(ln, bufs);
        char live[200]; wiz_live(live, sizeof live);
        int w2 = game_rect.w - 40 * sc, x0 = game_rect.x + 20 * sc, y0 = game_rect.y + game_rect.h / 3;
        fill_rect(x0 - 10 * sc, y0 - 10 * sc, w2 + 20 * sc, (n + 2) * 20 * sc + 20 * sc, behind_text(0xe0));
        outline_rect(x0 - 10 * sc, y0 - 10 * sc, w2 + 20 * sc, (n + 2) * 20 * sc + 20 * sc, 0xffffc828);
        for (int i = 0; i < n; i++) draw_text(x0, y0 + i * 20 * sc, sc, i == 0 ? 0xffc828 : 0xffffff, ln[i]);
        if (live[0]) draw_text(x0, y0 + (n + 1) * 20 * sc, sc, 0x88aaff, live);
    }
    if (map_active()) {
        char l1[160], l2[160]; map_text(l1, sizeof l1, l2, sizeof l2);
        int x0 = game_rect.x + 20 * sc, y0 = game_rect.y + game_rect.h / 3, w2 = game_rect.w - 40 * sc;
        fill_rect(x0 - 10 * sc, y0 - 10 * sc, w2 + 20 * sc, 60 * sc, behind_text(0xe0));
        outline_rect(x0 - 10 * sc, y0 - 10 * sc, w2 + 20 * sc, 60 * sc, 0xffffc828);
        draw_text(x0, y0, sc, 0xffc828, l1);
        draw_text(x0, y0 + 22 * sc, sc, 0xffffff, l2);
    }
    if (paused && !menu_open) draw_text(game_rect.x + 10 * sc, game_rect.y + 10 * sc, sc, 0xffffff, "PAUSED  (P to resume)");
    if (osd_text[0] && SDL_GetTicks() < osd_until) draw_text(game_rect.x + 10 * sc, game_rect.y + game_rect.h - 26 * sc, sc, 0xffffaa, osd_text);
    if (cfg.show_fps) {
        char b[128]; snprintf(b, sizeof b, "game %.1f fps  display %.0f fps  %dx %s  %s", fps_game, fps_display, effective_scale(), hdr_on ? (lw_video_gpu() ? "GPU HDR" : "CPU HDR") : lw_video_gpu() ? "GPU" : "CPU", lw_recomp_available() && lw_recomp_enabled ? "68k:recomp" : "68k:interp");
        draw_text(game_rect.x + game_rect.w - (int)strlen(b) * 9 * sc - 8 * sc, game_rect.y + 6 * sc, sc, 0x80ff80, b);
    }
}

static void present(void)
{
    compute_game_rect();
    int w, h; out_size(&w, &h);
    int t = cfg.sinden_border > 0 ? (int)(h * cfg.sinden_border / 1000.0 + 0.5) : 0;
    if (cfg.sinden_border > 0 && t < 2) t = 2;
    if (use_gl) {
        int s = effective_scale();
        if (lw_video_scale() != s) lw_video_set_scale(s);
        unsigned tex_id; bool flip = false; static int gpu_scale; static bool fresh;      /* fresh: a picture that the shader has not had yet */
        if (lw_video_gpu()) {
            const lw_gpu_frame *gf = lw_video_gpu_frame();
            if (gf && (new_frame || !gpu_tex || gpu_scale != s)) { gpu_tex = lw_gpu_render(gf, s); gpu_scale = s; fresh = true; }
            tex_id = gpu_tex; flip = false;
        } else {
            static int last_w;
            int fw, fh; const u32 *f = lw_video_frame(&fw, &fh);
            if (new_frame || !cpu_tex || fw != last_w) { cpu_tex = glp_upload(f, fw, fh); last_w = fw; fresh = true; }
            tex_id = cpu_tex;
        }
        new_frame = false;
        unsigned shaded = 0, fbo = hdr_begin(w, h);
        hdr_settings look = { cfg.hdr, hdr_peak(), cfg.hdr_paper, 2.2 * (1 + 0.06 * (cfg.hdr_contrast - 5)), cfg.hdr_wide != 0 };
        if (shader && tex_id && game_rect.w > 0 && game_rect.h >= LW_VIS_H) {      /* with fewer lines some shaders divide by zero */
            float shape = cfg.aspect == 3 ? 0.5625f : cfg.aspect == 0 ? 0.75f : (float)game_rect.h / game_rect.w;
            shaded = shd_draw(tex_id, (LW_VIS_W + 2 * lw_video_margin()) * s, LW_VIS_H * s, fresh, game_rect.w, game_rect.h, shape > 1 ? 1 : shape, fbo != 0);
            fresh = false;
            if (!shaded && !lwgl_lost()) { shader_failed = true; if (menu_open) shader = 0; else drop_failed_shader(); }
        }
        if (lwgl_known_lost()) return;          /* sync_hdr does the rest in the next turn */
        glp_begin(fbo, w, h);
        if (t) glp_fill(game_rect.x - t, game_rect.y - t, game_rect.w + 2 * t, game_rect.h + 2 * t, 0xffffffff);
        if (fbo && tex_id) {
            hdr_game(&look, shaded ? shaded : tex_id, tex_id, lw_video_margin(), s, game_rect.x, game_rect.y, game_rect.w, game_rect.h, !shaded && cfg.smooth);
            glp_resume();
        } else if (shaded) glp_game(shaded, game_rect.x, game_rect.y, game_rect.w, game_rect.h, flip, false);      /* already as large as on the screen */
        else if (tex_id) glp_game(tex_id, game_rect.x, game_rect.y, game_rect.w, game_rect.h, flip, cfg.smooth);
        draw_overlays(h);
        if (!fbo) { SDL_GL_SwapWindow(win); hdr_swapped(); }
        else if (hdr_show(&look, cfg.vsync)) { glp_begin(0, w, h); SDL_GL_SwapWindow(win); }      /* nobody sees this.  If the window grows, its edge is black then and not an old picture */
        return;
    }
    int fw, fh; const u32 *f = lw_video_frame(&fw, &fh);
    if (fw != tex_w || fh != tex_h) ensure_texture();
    SDL_UpdateTexture(tex, NULL, f, fw * 4);
    SDL_SetTextureScaleMode(tex, cfg.smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    if (t) {
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_Rect r = { game_rect.x - t, game_rect.y - t, game_rect.w + 2 * t, game_rect.h + 2 * t };
        SDL_RenderFillRect(ren, &r);
    }
    SDL_RenderCopy(ren, tex, NULL, &game_rect);
    draw_overlays(h);
    SDL_RenderPresent(ren);
}

#ifdef _WIN32
static void SDLCALL win_msg_hook(void *ud, void *hwnd, unsigned int msg, Uint64 wp, Sint64 lp)
{
    (void)ud;
    if (msg == WM_INPUT) rawgun_message(hwnd, msg, wp, lp);
}
#endif

/* ================================================================== */
int main(int argc, char **argv)
{
    (void)argc;
    /* base directory = folder of the exe */
    char *bp = SDL_GetBasePath();
    if (bp) { snprintf(base_dir, sizeof base_dir, "%s", bp); SDL_free(bp); }
    /* --data=<folder>: keep settings, saves and ROMs there (used by RecompLauncher) */
    for (int i = 1; i < argc; i++) if (!strncmp(argv[i], "--data=", 7)) {
        snprintf(base_dir, sizeof base_dir, "%s", argv[i] + 7);
        size_t l = strlen(base_dir);
        if (l && base_dir[l - 1] != '/' && base_dir[l - 1] != '\\') snprintf(base_dir + l, sizeof base_dir - l, "%s", "/");
    }
    load_settings();
    load_controls();
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-scale") && i + 1 < argc) cfg.internal_scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-window")) cfg.fullscreen = 0;
        else if (!strcmp(argv[i], "-fullscreen")) cfg.fullscreen = 1;
    }

    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        error_box(SDL_GetError()); return 1;
    }

    cfg.vsync = want_vsync();
    char zip[1100], mcu[1100];
    if (!find_roms(zip, sizeof zip, mcu, sizeof mcu)) { SDL_Quit(); return 1; }
    char err[256];
    if (!lw_load_roms(&roms, zip, mcu, err, sizeof err)) {
        char msg[512]; snprintf(msg, sizeof msg, "Could not load the ROMs from\n%s\n\n%s", zip, err);
        error_box(msg); cfg.rom_path[0] = 0; save_settings(); return 1;
    }
    if (!roms.have_mcu) {
        error_box("namcoc68.zip (MAME's Namco C68 I/O chip ROM, c68.bin) was not found.\n\n"
                  "Put it in the same folder as luckywld.zip or next to this program.");
        return 1;
    }
    save_settings();

    int ww, wh; window_size_for_scale(cfg.window_scale, &ww, &wh);
    /* the window always starts windowed; fullscreen is applied once everything is set up */
    Uint32 wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    /* OpenGL 3.3 first (needed for the GPU renderer); SDL's own renderer as a fallback */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    win = SDL_CreateWindow("Lucky & Wild", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh, wflags | SDL_WINDOW_OPENGL);
    if (win && gl_start(cfg.hdr != HDR_OFF)) use_gl = true;
    else {
        if (win) SDL_DestroyWindow(win);
        win = SDL_CreateWindow("Lucky & Wild", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh, wflags);
        if (!win) { error_box(SDL_GetError()); return 1; }
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (cfg.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
        if (!ren) { error_box(SDL_GetError()); return 1; }
        make_font_texture();
    }
    SDL_SetWindowMinimumSize(win, LW_VIS_W, LW_VIS_H);
#ifdef _WIN32
    {
        SDL_SysWMinfo info; SDL_VERSION(&info.version);
        if (SDL_GetWindowWMInfo(win, &info)) rawgun_init(info.info.win.window);
        SDL_SetWindowsMessageHook(win_msg_hook, NULL);
    }
#endif

    int cores = SDL_GetCPUCount();
    lw_video_set_threads(cores > 2 ? cores - 1 : 1);
    lw_machine_init(&machine, &roms);
    load_nvram();
    lw_video_init();
    lw_video_set_gpu(cfg.renderer == 0 && gpu_ok);
    shd_init(base_dir, use_gl ? SDL_GL_GetProcAddress : NULL); use_shader();
    update_auto_scale();
    ensure_texture();
    lw_machine_reset(&machine);
    machine.video_enabled = true;
    audio_open();
    apply_cursor();

    lw_hide_crosshair = cfg.hide_crosshair;
    dev_init();
    if (cfg.fullscreen) set_fullscreen(1);
    { SDL_Event ev; while (SDL_PollEvent(&ev)) {} }
    update_auto_scale(); ensure_texture();      /* the change to fullscreen was among the events just dropped */

    SDL_DisplayMode dm; int refresh = 60;
    if (SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(win), &dm) == 0 && dm.refresh_rate) refresh = dm.refresh_rate;

    Uint64 freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
    double acc = 0, fps_t = 0; int fps_n = 0;
    const double frame_time = 1.0 / LW_FPS;
    osd("F1 options   F5/F7 save/load state   Alt+Enter fullscreen   Esc quit");
    drop_failed_shader();

    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: quit = true; break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) focused = true;
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) focused = false;
                if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { update_auto_scale(); ensure_texture(); }
                break;
            case SDL_JOYDEVICEADDED:
            case SDL_JOYDEVICEREMOVED:
                dev_event(&e, osd);
                break;
            case SDL_KEYDOWN: {
                SDL_Keycode k = e.key.keysym.sym;
                bool alt = e.key.keysym.mod & KMOD_ALT;
                if ((k == SDLK_RETURN && alt) || k == SDLK_F11) { if (!e.key.repeat) set_fullscreen(!cfg.fullscreen); save_settings(); break; }
                if (map_active()) {
                    if (k == SDLK_ESCAPE) { map_update(2); osd("Controller remap cancelled"); }
                    break;
                }
                if (wiz_active()) {
                    if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) wiz_update(1);
                    else if (k == SDLK_ESCAPE) wiz_update(2);
                    if (!wiz_active()) save_settings();
                    break;
                }
                if (menu_open) {
                    if (k == SDLK_ESCAPE || k == SDLK_F1) close_menu();
                    else if (k == SDLK_UP) menu_move(-1);
                    else if (k == SDLK_DOWN) menu_move(1);
                    else if (k == SDLK_LEFT) menu_change(menu_sel, -1);
                    else if (k == SDLK_RIGHT || k == SDLK_RETURN || k == SDLK_SPACE) menu_change(menu_sel, +1);
                    break;
                }
                if (k == SDLK_ESCAPE) quit = true;
                else if (k == SDLK_F1) open_menu();
                else if (k == SDLK_p || k == SDLK_PAUSE) paused = !paused;
                else if (k == SDLK_F3) game_reset();
                else if (k == SDLK_F5 && !e.key.repeat) save_state();
                else if (k == SDLK_F7 && !e.key.repeat) load_state();
                else if (k == SDLK_F6 && !e.key.repeat) { next_slot((e.key.keysym.mod & KMOD_SHIFT) ? -1 : 1); save_settings(); }
                else if (!e.key.repeat) {
                    for (int i = 0; i < MAX_BIND; i++) if (binds[A_TEST][i] == e.key.keysym.scancode) {
                        ctl.test_mode = !ctl.test_mode; osd("Service / test mode %s", ctl.test_mode ? "ON" : "OFF");
                    }
                }
                break;
            }
            default: break;
            }
        }

        sync_hdr();
        if (quit && use_gl && (!glctx || lwgl_lost())) break;
        if (use_gl && !glctx) {                         /* the graphics driver is still restarting */
            static Uint32 gone; if (!gone) gone = SDL_GetTicks();
            SDL_Delay(200); gl_again(false);
            if (glctx) gone = 0;
            else if (SDL_GetTicks() - gone > 120000) { error_box("The graphics driver was restarted, and OpenGL did not come back.\n\nThe game ends now. Settings and high scores are saved."); quit = true; }
            continue;
        }
        if (wiz_active()) { wiz_update(0); if (!wiz_active()) save_settings(); }
        if (map_active()) { map_update(0); if (!map_active()) { save_settings(); osd("Controller buttons saved"); } }
        Uint64 now = SDL_GetPerformanceCounter();
        double dt = (double)(now - last) / freq; last = now;
        if (dt > 0.25) dt = 0.25;

        bool run = !paused && !menu_open && !(cfg.pause_unfocused && !focused);
        g_sound_volume = (cfg.mute_unfocused && !focused) ? 0.0f : cfg.volume / 100.0f;

        int frames_to_run = 0;
        bool lockstep = cfg.game_speed == 0 && cfg.fps_cap == 0 && refresh >= 59 && refresh <= 62;
        bool paced = cfg.fps_cap == CAP_GAME_RATE;      /* the wait at the end of this loop keeps the time */
        if (lockstep || paced) frames_to_run = 1;
        else {
            acc += dt;
            while (acc >= frame_time && frames_to_run < 4) { acc -= frame_time; frames_to_run++; }
            if (acc > frame_time * 4) acc = 0;
        }
        if (shader_due && SDL_TICKS_PASSED(SDL_GetTicks(), shader_due)) { use_shader(); if (!menu_open) drop_failed_shader(); }
        sync_wide(); sync_scale();
        if (run) steps = 0;
        if (run) {
            for (int i = 0; i < frames_to_run; i++) {
                gather_input(frame_time);
                lw_input_apply(&machine, &ctl, frame_time);
                lw_run_frame(&machine);
                new_frame = true;
            }
            if (frames_to_run) dev_rumble(&ctl, lw_sound_rumble(), focused);
        } else {
            gather_input(dt);
            /* a state loaded while paused: show its picture (one frame, so the
               screen is drawn from the loaded state).  The same after a change to or from 16:9 */
            for (; steps > 0; steps--) { lw_input_apply(&machine, &ctl, frame_time); lw_run_frame(&machine); new_frame = true; }
            static Uint32 last_stop; if (SDL_GetTicks() - last_stop > 200) { dev_rumble_stop(); last_stop = SDL_GetTicks(); }
        }
        /* How much real time one emulated frame takes, for the audio rate.  The first pictures do not count: they are slow, above all
           with a shader, and the sound would come out far too long and overflow the queue */
        bool catching_up = false;
        if (lockstep || paced) {
            static double ema; static int start, slow; double usual = paced ? frame_time : 1.0 / refresh;
            /* paced: after a late picture the next ones follow without a wait, until that is made up for */
            catching_up = paced && frame_interval_est < frame_time * 1.01 && dt > frame_time * 1.5 && dt < frame_time * 4;
            if (!ema) ema = usual;
            /* A single slow picture must not change the pitch.  So follow quickly only when the estimate is clearly wrong: too short if
               eight pictures in a row take longer, too long if more than 200 ms of sound are waiting */
            slow = dt > ema * 1.08 ? slow + 1 : 0;
            bool quickly = slow >= 8 || (dt < ema && SDL_GetQueuedAudioSize(audio_dev) > 48000 * 4 * 0.2);
            if (start < 30) start++;
            else if (dt > (paced ? 0 : 0.005) && dt < 0.05) ema += (dt - ema) * (quickly ? 0.2 : 0.02);
            frame_interval_est = paced && ema < usual * 1.001 ? usual : ema;
        } else frame_interval_est = 1.0 / LW_FPS;
        audio_push(catching_up);
        present();

        fps_t += dt; fps_n += run ? frames_to_run : 0;
        if (fps_t >= 0.5) { fps_measured = fps_n / fps_t; fps_t = 0; fps_n = 0; }
        /* steady readouts: rates smoothed over about two seconds */
        if (dt > 0) {
            double a = dt / 2.0; if (a > 1) a = 1;
            fps_display += (1.0 / dt - fps_display) * a;
            fps_game += ((run ? frames_to_run : 0) / dt - fps_game) * a;
        }
        /* display frame rate cap */
        if ((cfg.fps_cap >= 1 && cfg.fps_cap <= 3) || paced) {
            static const double caps[6] = { 0, 60.0, 120.0, 144.0, 0, LW_FPS };
            static Uint64 next_present;
            Uint64 interval = (Uint64)(freq / caps[cfg.fps_cap]);
            Uint64 t = SDL_GetPerformanceCounter();
            if (!next_present || t > next_present + interval * 4) next_present = t;
            next_present += interval;
            for (;;) {
                t = SDL_GetPerformanceCounter();
                if (t >= next_present) break;
                double left = (double)(next_present - t) / freq;
                if (left > 0.002) SDL_Delay((Uint32)((left - 0.0015) * 1000));
            }
        }
    }

    dev_rumble_stop();
    save_nvram();
    save_settings();
    if (losses) { char p[1100]; nvram_path(p, sizeof p); keep_on_disk(p); path_in_base(p, sizeof p, "LuckyWild.ini"); keep_on_disk(p); }
    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    if (glctx && !lwgl_lost()) { hdr_close(); shd_close(); }
    SDL_Quit();
    return 0;
}
