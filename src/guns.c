/* Light guns and mice, each one by itself.  See guns.h */
#include "guns.h"
#include "lw.h"
#include <ctype.h>
#include <string.h>

typedef struct {
    const void *id; char path[300], name[80];
    bool here;                  /* plugged in */
    bool sent;                  /* something has come from it */
    bool gun;                   /* it says where it points.  A mouse only says how far it was moved */
    bool past;                  /* the last time, that was past the edge of the screen */
    bool placed; double x, y;   /* where it is, or was last on the screen */
    unsigned down;              /* buttons that are pressed */
    unsigned tapped, before;    /* pressed since the last picture, perhaps let go again already.  before: the same for the picture before */
    unsigned held;              /* down since the menu was closed: they do nothing until they are let go */
} device;
#define DEVICES 32                      /* many keyboards and receivers come with a mouse as well */
static device all[DEVICES]; static int count;

static struct { char path[300], name[80]; } picked[2];
static int has[2] = { -1, -1 };         /* the gun of each player, as long as it is plugged in */
static int last = -1;                   /* the one that was moved last, and the Windows pointer with it */
static bool front = true, left_handed, unsaved;
static gun_rect window = { 0, 0, 1920, 1080 };
static unsigned pointer_down, pointer_held; static double pointer_x, pointer_y; static bool pointer_known;
static int mouse = -1;                  /* the one that was used last of those that are not Wild's gun */
static struct { double x, y; bool known; } aim[2];      /* where the players aimed the last time, in pixels of the desktop */

/* ================================================================== */
/* whose gun is which                                                   */
/* ================================================================== */
static bool same(const char *a, const char *b)
{
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
    return tolower((unsigned char)*a) == tolower((unsigned char)*b);
}

/* four hexadecimal digits after this word, as text, or NULL */
static const char *digits(const char *path, const char *word)
{
    for (; *path; path++) {
        int i = 0; while (word[i] && toupper((unsigned char)path[i]) == word[i]) i++;
        if (word[i]) continue;
        const char *d = path + i; for (i = 0; i < 4; i++) if (!isxdigit((unsigned char)d[i])) return NULL;
        return d;
    }
    return NULL;
}
static bool same4(const char *a, const char *b) { for (int i = 0; i < 4; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false; return true; }

/* A path is \\?\HID#VID_2341&PID_8042&MI_02#7&1a2b3c4d&0&0000#{...}: what it is, then where it is plugged in.
   2: the same kind of gun, and the same part of it if it consists of several.  1: only the USB ID is the same.  0: another kind */
static int alike(const char *a, const char *b)
{
    const char *va = digits(a, "VID_"), *vb = digits(b, "VID_"), *pa = digits(a, "PID_"), *pb = digits(b, "PID_");
    if (!va || !vb || !pa || !pb || !same4(va, vb) || !same4(pa, pb)) return 0;
    for (pa += 4, pb += 4; *pa && *pa != '#' && tolower((unsigned char)*pa) == tolower((unsigned char)*pb); pa++, pb++) {}
    return (!*pa || *pa == '#') && (!*pb || *pb == '#') ? 2 : 1;
}

/* After every change: by its path, or if that is gone, because it is in another USB port now, by its USB ID, if only one has it */
static void find(bool gone)          /* gone: something has been unplugged */
{
    int had[2] = { has[LUCKY], has[WILD] };
    has[LUCKY] = has[WILD] = -1;
    for (int p = 0; p < 2; p++) for (int i = 0; i < count; i++) if (picked[p].path[0] && all[i].here && i != has[LUCKY] && same(all[i].path, picked[p].path)) has[p] = i;
    /* nobody takes away one that was found by its ID and is being used.  But as long as nothing has come from it, there may be another one: Windows names them one by one */
    for (int p = 0; p < 2; p++) { int i = had[p]; if (has[p] < 0 && i >= 0 && i != has[!p] && all[i].here && (gone || all[i].sent) && alike(all[i].path, picked[p].path)) has[p] = i; }
    for (int p = 0; p < 2; p++) for (int how = 2; how > 0 && has[p] < 0 && picked[p].path[0]; how--) {
        int n = 0, k = -1;
        for (int i = 0; i < count; i++) if (all[i].here && i != has[!p] && alike(all[i].path, picked[p].path) >= how) { n++; k = i; }
        if (n == 1) has[p] = k;
    }
}

static int picking = -1, pulled;
void guns_pick(void) { picking = LUCKY; }
int guns_picking(void) { return picking; }
bool guns_new(void) { bool yes = unsaved; unsaved = false; return yes; }

static void take(int player, int i)
{
    snprintf(picked[player].path, sizeof picked[player].path, "%s", i < 0 ? "" : all[i].path);
    snprintf(picked[player].name, sizeof picked[player].name, "%s", i < 0 ? "" : all[i].name);
    has[player] = -1; unsaved = true;
}
static void pulled_trigger(int i)
{
    if (!all[i].path[0]) return;        /* it could not be found again */
    if (picking == LUCKY) { pulled = i; picking = WILD; }
    else if (i != pulled) { take(LUCKY, pulled); take(WILD, i); picking = -1; find(false); }
}
void guns_pick_end(void)
{
    if (picking == WILD) { take(LUCKY, pulled); take(WILD, -1); find(false); }
    picking = -1;
}
void guns_forget(void) { take(LUCKY, -1); take(WILD, -1); picking = -1; find(false); }

const char *guns_picked(int player) { return !picked[player].path[0] ? NULL : picked[player].name[0] ? picked[player].name : picked[player].path; }
bool guns_has(int player) { return has[player] >= 0; }

static const char *const keys[2] = { "gun_lucky", "gun_wild" };
bool guns_load(const char *key, const char *value)
{
    for (int p = 0; p < 2; p++) {
        size_t n = strlen(keys[p]);
        if (strncmp(key, keys[p], n)) continue;
        if (!key[n]) { snprintf(picked[p].path, sizeof picked[p].path, "%s", value); find(false); return true; }
        if (!strcmp(key + n, "_name")) { snprintf(picked[p].name, sizeof picked[p].name, "%s", value); return true; }
    }
    return false;
}
void guns_save(FILE *f)
{
    fprintf(f, "; gun_lucky, gun_wild: their light guns, or mice, as picked with F1 > Controls > Gun test.  Empty: the Windows pointer aims for Lucky\n");
    for (int p = 0; p < 2; p++) fprintf(f, "%s=%s\n%s_name=%s\n", keys[p], picked[p].path, keys[p], picked[p].name);
}

/* ================================================================== */
/* what Windows says                                                    */
/* ================================================================== */
void guns_left_handed(bool yes) { left_handed = yes; }

static int known(const void *id) { for (int i = 0; i < count; i++) if (all[i].here && all[i].id == id) return i; return -1; }

bool guns_known(const void *id) { return known(id) >= 0; }

void guns_plugged(const void *id, const char *path)
{
    int i = known(id);
    for (int k = 0; i < 0 && k < count; k++) if (path[0] && same(all[k].path, path)) i = k;       /* it was here before */
    if (i < 0 && count < DEVICES) i = count++;
    for (int k = 0; i < 0 && k < count; k++) if (!all[k].here) i = k;
    if (i < 0) return;
    device *d = &all[i];
    if (!same(d->path, path)) { memset(d, 0, sizeof *d); if (last == i) last = -1; }
    d->id = id; d->here = true; d->down = d->tapped = d->held = 0;
    snprintf(d->path, sizeof d->path, "%s", path);
    find(false);
}

/* Asking a device for its name can take long, so that is done only for those in the list, and only once */
const void *guns_nameless(const char **path)
{
    for (int i = 0; i < count; i++) if (all[i].here && all[i].sent && !all[i].name[0]) { *path = all[i].path; return all[i].id; }
    *path = NULL; return NULL;
}
void guns_named(const void *id, const char *name)
{
    int i = known(id), n = 0;
    if (i < 0) return;
    /* only what the game's own letters can show */
    for (const unsigned char *s = (const unsigned char *)name; *s && n < (int)sizeof all[i].name - 1; s++) if ((*s & 0xc0) != 0x80) all[i].name[n++] = *s < 32 || *s > 126 ? '?' : (char)*s;
    all[i].name[n] = 0;
    if (!n) snprintf(all[i].name, sizeof all[i].name, "Mouse");
    for (int p = 0; p < 2; p++) if (has[p] == i && strcmp(picked[p].name, all[i].name)) { snprintf(picked[p].name, sizeof picked[p].name, "%s", all[i].name); unsaved = true; }      /* picked with the first thing it ever sent */
}

void guns_unplugged(const void *id)
{
    int i = known(id);
    if (i < 0) return;
    all[i].here = all[i].sent = false; all[i].down = all[i].tapped = all[i].held = 0;
    if (last == i) last = -1;
    find(true);
}

void guns_still_here(bool (*here)(const void *id)) { for (int i = 0; i < count; i++) if (all[i].here && all[i].path[0] && !here(all[i].id)) guns_unplugged(all[i].id); }

static device *from(const void *id)
{
    int i = front ? known(id) : -1;
    if (i < 0) return NULL;
    all[i].sent = true;
    if (i != has[WILD]) mouse = i;
    return &all[i];
}

void guns_point(const void *id, int x, int y, gun_rect screen)
{
    device *d = from(id);
    if (!d) return;
    /* A shot past the edge comes as the lower left corner.  Nobody aims there, so it may be a little beside it: two pixels of 1080 */
    last = (int)(d - all); d->gun = true; d->past = x < 128 && y > 65535 - 128;
    if (!d->past) { d->x = screen.x + x * screen.w / 65536; d->y = screen.y + y * screen.h / 65536; d->placed = true; }
}

void guns_move(const void *id, double dx, double dy)
{
    device *d = from(id);
    if (!d) return;
    if (!d->placed) { d->x = pointer_known ? pointer_x : window.x + window.w / 2; d->y = pointer_known ? pointer_y : window.y + window.h / 2; d->placed = true; }
    double right = window.x + window.w - 1, bottom = window.y + window.h - 1;
    last = (int)(d - all); d->x += dx; d->y += dy; d->past = false;
    if (d->x > right) d->x = right;
    if (d->x < window.x) d->x = window.x;
    if (d->y > bottom) d->y = bottom;
    if (d->y < window.y) d->y = window.y;
}

static unsigned swapped(unsigned b) { return (b & ~(GUN_TRIGGER | GUN_RIGHT)) | (b & GUN_TRIGGER ? GUN_RIGHT : 0) | (b & GUN_RIGHT ? GUN_TRIGGER : 0); }

void guns_press(const void *id, unsigned down, unsigned up)
{
    device *d = from(id);
    if (!d) return;
    if (left_handed && !d->gun && d->path[0]) { down = swapped(down); up = swapped(up); }      /* without a path: a touchpad, where Windows has done it already */
    d->down = (d->down & ~up) | down; d->tapped |= down; d->held &= ~(up | down);
    if (picking >= 0 && (down & GUN_TRIGGER)) pulled_trigger((int)(d - all));
}

void guns_let_go(void) { for (int i = 0; i < count; i++) all[i].down = all[i].tapped = all[i].before = all[i].held = 0; }

void guns_front(bool in_front)
{
    /* what was still down when the game comes back has to be let go first */
    if (!in_front) guns_let_go(); else if (!front) pointer_held = pointer_down;
    front = in_front;
}

/* ================================================================== */
/* what they do in the game                                             */
/* ================================================================== */
void guns_hold(unsigned pointer)
{
    for (int i = 0; i < count; i++) { all[i].held = all[i].down; all[i].tapped = 0; }
    pointer_held = pointer;
}

void guns_to_picture(const gun_view *v, double x, double y, double *nx, double *ny)
{
    *nx = (x - v->picture.x) / v->picture.w * (LW_VIS_W + 2 * v->margin) - v->margin;
    *ny = (y - v->picture.y) / v->picture.h * LW_VIS_H;
}

/* A mouse that is moved further than the crosshair can go does not have to come back all that way */
static void keep_within(const gun_view *v, device *d)
{
    double kx = v->picture.w / (LW_VIS_W + 2 * v->margin), ky = v->picture.h / LW_VIS_H;
    double left = v->picture.x + (v->xmin + v->margin) * kx, right = v->picture.x + (v->xmax + v->margin) * kx, upper = v->picture.y + v->ymin * ky, lower = v->picture.y + v->ymax * ky;
    d->x = d->x < left ? left : d->x > right ? right : d->x; d->y = d->y < upper ? upper : d->y > lower ? lower : d->y;
}

static unsigned pressed(int i) { return (all[i].down | all[i].tapped) & ~all[i].held; }

void guns_read(const gun_view *v, const gun_pointer *pointer, gun_player out[2])
{
    memset(out, 0, 2 * sizeof *out);
    bool shifted = v->window.x != window.x || v->window.y != window.y;      /* the window takes the pointer along: nobody has moved it */
    window = v->window; pointer_x = pointer->x; pointer_y = pointer->y; pointer_known = true;
    pointer_held &= pointer->down; if (front) pointer_down = pointer->down;
    if (v->picture.w <= 0 || v->picture.h <= 0) return;         /* nothing has been drawn yet */
    /* Wild's gun moves the Windows pointer as well.  So as long as it is there, a Lucky without a gun has what was used last of the others */
    bool each = has[LUCKY] >= 0 || has[WILD] >= 0;
    if (mouse >= 0 && (!all[mouse].here || mouse == has[WILD])) mouse = -1;
    for (int p = 0; p < 2; p++) {
        gun_player *o = &out[p]; double x, y; bool stays;
        int i = has[p] >= 0 ? has[p] : p == LUCKY && each ? mouse : -1;
        if (i >= 0) {
            if (v->playing && !all[i].gun) keep_within(v, &all[i]);
            x = all[i].x; y = all[i].y; stays = !all[i].placed;
            o->trigger = pressed(i) & GUN_TRIGGER; o->start = pressed(i) & GUN_MIDDLE;
        } else if (p == LUCKY && !each) {
            /* as ever: the Windows pointer.  A single gun that is not picked moves it too, and shots past the edge take it into the corner */
            unsigned down = pointer->down & ~pointer_held; double nx, ny;
            x = pointer->x; y = pointer->y; stays = last >= 0 && all[last].gun && all[last].past;
            guns_to_picture(v, x, y, &nx, &ny);
            bool inside = nx >= -v->margin && nx < LW_VIS_W + v->margin && ny >= 0 && ny < LW_VIS_H;
            o->trigger = (down & GUN_TRIGGER) && (inside || pointer->fires_anywhere); o->start = down & GUN_MIDDLE; o->gas = down & GUN_RIGHT;
        } else continue;
        if (!stays) { o->moved = aim[p].known && !shifted && (x != aim[p].x || y != aim[p].y); aim[p].x = x; aim[p].y = y; aim[p].known = true; }
        if (!aim[p].known) continue;
        o->aims = true;
        guns_to_picture(v, aim[p].x, aim[p].y, &o->x, &o->y);
        o->x = o->x < v->xmin ? v->xmin : o->x > v->xmax ? v->xmax : o->x;
        o->y = o->y < v->ymin ? v->ymin : o->y > v->ymax ? v->ymax : o->y;
    }
    for (int i = 0; i < count; i++) {
        if (each && i != has[WILD] && (pressed(i) & GUN_RIGHT)) out[LUCKY].gas = true;       /* Lucky drives: with the pedal of the gun, or any mouse */
        all[i].before = all[i].tapped; all[i].tapped = 0;
    }
}

int guns_list(gun_info *out, int n)
{
    int k = 0;
    for (int i = 0; i < count && k < n; i++) if (all[i].here && all[i].sent) {
        const char *v = digits(all[i].path, "VID_"), *p = digits(all[i].path, "PID_");
        out[k] = (gun_info){ all[i].name, "", all[i].gun, all[i].past, i == has[WILD] ? WILD : i == has[LUCKY] || has[LUCKY] < 0 ? LUCKY : -1, all[i].placed, all[i].x, all[i].y, all[i].down | all[i].before };
        if (v && p) snprintf(out[k].usb, sizeof out[k].usb, "USB %.4s:%.4s", v, p);
        k++;
    }
    return k;
}
