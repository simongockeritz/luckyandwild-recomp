/* 16:9 picture.
 *
 * The arcade screen is 288 columns wide.  At 16:9 the renderers draw LW_WIDE more on each side.  Two rules:
 * the game runs exactly as it does at 4:3, and the middle 288 columns are the arcade picture, quirks included
 * (but for stray lines and corners: widen_windscreen and lw_video_render_lines in video.c).  What is added
 * here shows at the sides only.
 *
 * Most of what the game gives the video chips carries on there by itself: sky, ground, road.  This file deals
 * with the parts the game only prepares for 288 columns, and only while the cockpit is on the screen: the
 * title, map and score screens stay 288 wide with black sides.  At 4:3 nothing here runs.
 *
 *   far hills and skyline   The game keeps a 40 tile wide window of a 128 tile panorama in
 *                           tilemap RAM.  The sides get a copy of that RAM with the other 24
 *                           columns filled from the same panorama.
 *   cockpit                 The art is 304 pixels wide and the tilemap 512.  In the same copy the empty
 *                           columns get what belongs beside it: its edge, repeated, with an air vent in
 *                           the dashboard on either side, and once the car is damaged, broken glass and
 *                           dents as well, made from the art's own ends.
 *   on the windscreen       Holes, cracks, flash and splinters when it breaks, and the fire when we are
 *                           hit, are made for 288 columns.  They go on at the sides, mirrored at the
 *                           old edges: here the sprites, in video.c the cracks.
 *   sprites                 Buildings, cars, smoke: the sub CPU leaves out what the arcade screen
 *                           would not show.  For the sides its routine runs a second time, on a copy
 *                           of its memory and with the limits in its program moved outwards.
 *   guns                    The sub CPU limits the aim to columns 0-287, then stores it in one word
 *                           per player that the crosshairs, hit tests and bullet marks all read.
 *                           If a gun points further out its real position is stored there instead.
 */
#include "lw.h"
#include "m68k.h"
#include <string.h>

u16 lw_m68k_read16(int cpu, u32 a);
void lw_cpu68k_rehearse(void);

bool lw_wide_on;             /* this frame is a driving scene at 16:9 */

/* The game adds $26 to sprite positions, so the old edges are $26 and $146. */
#define LEFT  ((u16)(0x26 - LW_WIDE))
#define RIGHT ((u16)(0x146 + LW_WIDE))
#define HALF  ((u16)((LW_VIS_W + 2 * LW_WIDE) / 2))
/* sub CPU program: address of the word, its value in the ROM, its value at 16:9 */
static const struct { u32 addr; u16 rom, wide; } limits[] = {
    /* scenery made of several parts (six versions of one loop): right edge left of the screen, left edge right of it.
       Parts that end at $400 or more go too: the video chip has no such position */
    { 0x06d0e, 0x0025, (u16)(LEFT - 1) }, { 0x06d28, 0x0146, RIGHT },
    { 0x0712c, 0x0025, (u16)(LEFT - 1) }, { 0x07146, 0x0146, RIGHT },
    { 0x0739c, 0x0025, (u16)(LEFT - 1) }, { 0x073b6, 0x0146, RIGHT },
    { 0x07716, 0x0025, (u16)(LEFT - 1) }, { 0x07730, 0x0146, RIGHT },
    { 0x07970, 0x0025, (u16)(LEFT - 1) }, { 0x0798a, 0x0146, RIGHT },
    { 0x075fa, 0x0025, (u16)(LEFT - 1) }, { 0x07614, 0x0146, RIGHT },
    { 0x06d16, 0x0400, 0x0800 }, { 0x07134, 0x0400, 0x0800 }, { 0x073a4, 0x0400, 0x0800 },
    { 0x0771e, 0x0400, 0x0800 }, { 0x07978, 0x0400, 0x0800 }, { 0x07602, 0x0400, 0x0800 },
    /* one picture repeated across the screen (two versions) */
    { 0x03118, 0x0146, RIGHT }, { 0x03146, 0x0026, LEFT },
    { 0x06786, 0x0146, RIGHT }, { 0x067b4, 0x0026, LEFT },
    /* a street crossing ours: position and width */
    { 0x0306e, 0x0026, LEFT }, { 0x03074, 0x0120, LW_VIS_W + 2 * LW_WIDE },
    /* black around a tunnel mouth: two halves above it (the second starts at $b6 either way), then left and right of it */
    { 0x06f46, 0x0026, LEFT }, { 0x06f4e, 0x0090, HALF }, { 0x06f74, 0x0090, HALF },
    { 0x06f9c, 0x0026, LEFT }, { 0x06fa6, 0x0026, LEFT }, { 0x06fea, 0x0146, RIGHT }, { 0x06ff2, 0x0146, RIGHT },
    /* things skipped once their middle is a fixed distance outside the picture.  Smoke and fire clouds (up to 512 wide)
       had 32 columns, so they vanished in plain sight; they now get half their width.
       $c770: the branch after the first compare, from unsigned (bhi) to signed (bgt), or everything left of $0 goes */
    { 0x0c76e, 0x0166, RIGHT + 256 }, { 0x0c770, 0x624a, 0x6e4a }, { 0x0c774, 0x0006, (u16)(LEFT - 256) },
    /* everything else on the road: no limit to speak of, columns() sorts out what is in the picture */
    { 0x03f04, 0x01d6, RIGHT + 6000 }, { 0x03f0a, 0xff96, (u16)(LEFT - 6000) },
    /* roadside objects in pairs, and rows of one picture: the same distance as before from the new edges */
    { 0x03778, 0xffe6, (u16)(LEFT - 64) }, { 0x0379c, 0x0186, RIGHT + 64 }, { 0x037a2, 0xffe6, (u16)(LEFT - 64) },
    { 0x036e8, 0xfee6, (u16)(LEFT - 320) }, { 0x0370c, 0x0186, RIGHT + 64 },
};

/* ---- sprites at the sides ----
 * The sub CPU builds the list of sprites once for every picture.  Just before it starts, the same routine runs on the
 * side: on copies of its RAM and of the RAM it shares with the main CPU, to its end, with the limits above.  The real
 * run knows nothing of it.  Then the two lists are compared.  What is in both shows at the sides as well.  What only
 * the second run has is extra: the arcade machine has taken it out of the picture, but at the sides it still has a way
 * to go.
 *
 * Of an extra thing the middle shows nothing, so at the sides it would look cut off.  Instead it moves out of the
 * middle at once, by as many columns as it still takes up there, and slides away.  If that is far it goes everywhere at
 * once, as on the arcade machine, and stays away.
 *
 * What is very near is not even on the main CPU's list any more: past a set distance the numbers for its size no longer
 * fit in 16 bits.  In the second run it is put back on the list with a type that draws nothing, the routine still works
 * out its position, and its last picture is drawn there, enlarged to match. */
static struct { u8 program[0x40000], ram[0x40000]; u16 shared[0x8000], sprites[256][8]; } side;    /* memory of the second run */
#define SHARED(a) side.shared[((a) & 0xffff) >> 1]
#define LIST      0x40d000      /* what to draw, nearest first: offsets from THINGS */
#define LIST_N    0x40d400
#define THINGS    0x40a800      /* $80 bytes each (cars $100): type, x, height, 0, distance along the road, ... */
#define FROM_US   0x22          /* distance from us, 32 bits */
#define CLOUDS    0x40d800      /* smoke and fire, $40 bytes each: type, distance, ... */
#define COUNTER   0x100038
#define SPRITES_N 0x100180      /* sprites so far, less one */
#define UNUSED    0x3f800       /* the program ROM is empty from $3f644 on */
enum { SPARKS = 18, SCENERY = 53, NTHINGS = 73, NOBODY = NTHINGS + 16 };        /* cars, 16 sparks, things thrown, scenery; clouds */
#define NSPR      24
static struct thing { u16 type; bool back; int n, z, step, pic_z, x, y; u16 spr[NSPR][8]; } things[NTHINGS];
static int cloud_z[NOBODY - NTHINGS];
static bool gone[NOBODY + 1];                   /* away at the sides too, until the arcade machine shows it again */
static int cur = -1; static u32 cur_spr;        /* the thing or cloud being drawn, address of its first sprite */
static u8 owner[256]; static int nsprites;      /* whose sprites they are */
static enum { NONE, REAL_RUN, BUILT, COMPARED } stage;

static int sext(int v, int bits) { int s = 1 << (bits - 1); return ((v & (2 * s - 1)) ^ s) - s; }
static u16 word(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }
static void set_word(u8 *p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static int distance(int off) { return (int)((u32)SHARED(THINGS + FROM_US + off) << 16 | SHARED(THINGS + FROM_US + 2 + off)); }

/* sprites: 0 format, 2 x, 3 y, 4 width and flip, 5 height and flip, 6 window, priority and colour.  Positions have 11 bits in
   the video chip and sizes 10.  At the sides both have 15, or what is near would not fit (add_sprites in video.c).  Not 16:
   when the game flips a sprite it often turns bit 15 of its position too */
#define FORMAT(e) (m->v.spriteram + 0x2000 + ((e)[0] & 0x7ff) * 4)      /* 1: columns and rows of tiles, 2, 3: hot spot */
#define BITS      15

/* from the position in its record to a sprite's first column or row */
static int first(u16 size, int tiles, u16 hot)
{
    int len = size & 0x7fff, h = (int)(((u32)(hot & 0xff) * (((u32)len << 16) / ((tiles & 15 ? tiles & 15 : 16) * 16)) + 0x8000) >> 16);
    if (hot & 0x100) h = -h;
    return size & 0x8000 ? h - len : -h;
}

/* position and size for columns or rows a to b-1.  False if that is more than there are bits for */
static bool put(u16 *at, u16 *size, int a, int b, int tiles, u16 hot)
{
    if (b - a >= 1 << (BITS - 1)) return false;
    *size = (u16)((*size & 0x8000) | (b - a)); a -= first(*size, tiles, hot); *at = (u16)a;
    return sext(a, BITS) == a;
}

/* a sprite's columns x0 to x1-1.  False if it is not in the picture */
static bool columns(const lw_machine *m, const u16 *e, int column0, int margin, int *x0, int *x1)
{
    const u16 *fmt = FORMAT(e);
    *x0 = sext(e[2], BITS) + first(e[4], fmt[1] >> 4, fmt[2]) - column0; *x1 = *x0 + (e[4] & 0x7fff);
    return *x1 > *x0 && (e[5] & 0x7fff) && *x1 > -LW_WIDE - margin && *x0 < LW_VIS_W + LW_WIDE + margin;
}

/* what can be seen of it through the windscreen (rows 48 to 167): of a tree close by only the trunk, because the crown is above.
   x0 and x1, from columns(), become its first and last column there, but for those with fewer rows than least that do not reach
   into the lower half.  Returns the rows of the tallest column, or 0.  row0: screen row 0 in sprite positions */
static int seen(const lw_machine *m, const u16 *e, int row0, int least, int *x0, int *x1)
{
    static u8 ends[0x4000][16], known[0x4000];                          /* of every row of a tile: first and last pixel, $f0 if it is empty */
    const u16 *fmt = FORMAT(e), *tiles = m->v.spriteram + 0x4000; int nc = fmt[1] >> 4 & 15, nr = fmt[1] & 15, lo = 9999, hi = -1, most = 0, rows[256] = { 0 }; bool low[256] = { false };
    if (!nc) nc = 16;
    if (!nr) nr = 16;
    int w = *x1 - *x0, h = e[5] & 0x7fff, y = sext(e[3], BITS) + first(e[5], fmt[1], fmt[3]) - row0;
    for (int r = 0; r < nr * 16; r++) {
        int at = e[5] & 0x8000 ? nr * 16 - 1 - r : r, y0 = y + at * h / (nr * 16), y1 = y + (at + 1) * h / (nr * 16);
        if (y0 < 48) y0 = 48;
        if (y1 > 168) y1 = 168;
        if (y0 >= y1) continue;
        for (int c = 0; c < nc; c++) {
            u16 t = tiles[(fmt[0] + r / 16 * nc + c) & 0x7fff];
            if (t & 0x8000) continue;
            t = (t + e[1]) & 0x3fff;
            if (!known[t]) {
                for (int i = 0; i < 16; i++) {
                    const u8 *p = m->rom->spr + t * 256 + i * 16; int a = 0, b = 15;
                    while (a < 16 && p[a] == 0xff) a++;
                    while (b > a && p[b] == 0xff) b--;
                    ends[t][i] = a == 16 ? 0xf0 : (u8)(a << 4 | b);
                }
                known[t] = 1;
            }
            int v = ends[t][r & 15];
            if (v != 0xf0) for (int i = v >> 4; i <= (v & 15); i++) { rows[c * 16 + i] += y1 - y0; low[c * 16 + i] |= y1 > 108; }
        }
    }
    for (int i = 0; i < nc * 16; i++) {
        if (rows[i] > most) most = rows[i];
        if (rows[i] < least && !low[i]) continue;
        if (lo > i) lo = i;
        hi = i + 1;
    }
    if (hi < 0) return 0;
    if (e[4] & 0x8000) { int a = nc * 16 - hi; hi = nc * 16 - lo; lo = a; }
    *x1 = *x0 + (hi * w + nc * 16 - 1) / (nc * 16); *x0 += lo * w / (nc * 16);
    return most;
}

static u16 *sprite(u32 a) { return side.sprites[(a & 0xfff) >> 4]; }

/* the sprites of the current thing end here */
static void end_at(u32 a)
{
    u8 *n = side.ram + (SPRITES_N & 0x3ffff);
    set_word(n, (u16)(word(n) + (int)(a - m68k_get_reg(NULL, M68K_REG_A4)) / 16));
    m68k_set_reg(M68K_REG_A4, a);
    for (u32 s = cur_spr; s < a; s += 16) owner[(s & 0xfff) >> 4] = (u8)cur;
}

/* the routine is about to go through the list */
static void list_near(const lw_machine *m)
{
    static u32 last; u32 sum = 0; u16 *list = &SHARED(LIST); int n = SHARED(LIST_N); bool listed[NTHINGS] = { false };
    for (u32 a = THINGS; a <= LIST_N; a += 2) sum = sum * 31 + SHARED(a);
    bool same = sum == last; last = sum;                        /* while the game stands still it goes through the same list again */
    for (int i = 0; i < n && i < 256; i++) if (list[i] >> 7 < NTHINGS) listed[list[i] >> 7] = true;
    for (int k = 0; k < NTHINGS; k++) {
        struct thing *t = &things[k]; u16 *type = &SHARED(THINGS + k * 0x80);
        t->back = false;
        if (listed[k] || gone[k] || n >= 250) t->n = 0;
        if (!t->n) continue;
        /* where it is now, or would be: sparks and things thrown are gone from the game as soon as they are near */
        int z = *type ? distance(k * 0x80) : same ? t->z : t->z + t->step, near = 0xa0;
        if (*type) t->step = z - t->z;
        t->z = z;
        if (k >= SCENERY) near = word(m->rom->master + 0x13c48 + t->type * 8 + 2);      /* by type */
        if (z > near || z <= 0x2a || (*type ? *type != t->type || t->step > 200 || t->step < -200 : t->step > -12)) { t->n = 0; continue; }
        *type = t->type | 0x8000;
        SHARED(THINGS + FROM_US + k * 0x80) = 0; SHARED(THINGS + FROM_US + 2 + k * 0x80) = (u16)z;
        int p = 0, before = k < SPARKS || k >= SPARKS + 16;     /* at the same distance sparks come first, as they do in the game */
        while (p < n && distance(list[p]) / 4 < z / 4 + before) p++;
        memmove(list + p + 1, list + p, (size_t)(n - p) * sizeof *list);
        list[p] = (u16)(k * 0x80); n++;
        t->back = true;
    }
    SHARED(LIST_N) = (u16)n;
}

/* its position is known: x, y */
static void draw_near(const lw_machine *m, const struct thing *t, int x, int y)
{
    u32 to = cur_spr;
#define GROWN(v) ((v) * t->pic_z / t->z)
    for (int i = 0; i < t->n && (to & 0xfff) < 0xfe0; i++) {
        u16 *e = memcpy(sprite(to), t->spr[i], 16); const u16 *fmt = FORMAT(e);
        int x0 = sext(e[2], BITS) + first(e[4], fmt[1] >> 4, fmt[2]) - t->x, x1 = x0 + (e[4] & 0x7fff);
        int y0 = sext(e[3], BITS) + first(e[5], fmt[1], fmt[3]) - t->y, y1 = y0 + (e[5] & 0x7fff);
        if (put(&e[2], &e[4], x + GROWN(x0), x + GROWN(x1), fmt[1] >> 4, fmt[2]) && put(&e[3], &e[5], y + GROWN(y0), y + GROWN(y1), fmt[1], fmt[3])) to += 16;
    }
#undef GROWN
    end_at(to);
}

/* the routine for its type is back: keep the picture */
static void drawn(const lw_machine *m, struct thing *t)
{
    u32 end = m68k_get_reg(NULL, M68K_REG_A4), to = cur_spr;
    bool out = t->type < 0x30 && (t->x > 0x1d6 || t->x < -0x6a);        /* the real run skips it */
    for (u32 a = cur_spr; a < end; a += 16) {
        int x0, x1;
        if (columns(m, sprite(a), 0x26, 16, &x0, &x1)) {                /* 16: the picture shakes */
            if (t->n < NSPR) memcpy(t->spr[t->n], sprite(a), 16);
            t->n++;
        } else if (out) continue;                                       /* no need to fill the list with these */
        if (to != a) memcpy(sprite(to), sprite(a), 16);
        to += 16;
    }
    if (t->n > NSPR) t->n = 0;
    end_at(to);
}

/* memory as the second run sees it.  Some of its reads tell where the routine is */
u16 lw_wide_read(u32 a)
{
    const lw_machine *m = g_lw; a &= 0xfffffe;
    if (a < 0x40000) return word(side.program + a);
    if (a >= 0x100000 && a < 0x140000) {
        if (a == COUNTER && cur >= 0) {                                 /* the thing is drawn */
            if (cur < NTHINGS && !things[cur].back) drawn(m, &things[cur]);
            cur = -1;
        } else if (a == SPRITES_N && cur >= NTHINGS && m68k_get_reg(NULL, M68K_REG_PPC) == 0xc7b4) {      /* the cloud is */
            end_at(m68k_get_reg(NULL, M68K_REG_A4)); cur = -1;
        }
        return word(side.ram + (a & 0x3ffff));
    }
    if (a >= 0x400000 && a < 0x410000) {
        if (a == LIST_N) { cur = -1; list_near(m); }
        else if (a >= THINGS && a < THINGS + NTHINGS * 0x80 && !(a & 0x7f) && m68k_get_reg(NULL, M68K_REG_PPC) == 0x3ef0) {     /* a thing's position is ready */
            cur = (int)(a - THINGS) >> 7; cur_spr = m68k_get_reg(NULL, M68K_REG_A4);
            struct thing *t = &things[cur]; int x = (s16)m68k_get_reg(NULL, M68K_REG_D2), y = (s16)m68k_get_reg(NULL, M68K_REG_D3), z = distance((int)(a - THINGS));
            if (t->back) draw_near(m, t, x, y);
            else {
                u16 type = SHARED(a);
                t->step = t->type == type ? z - t->z : 0;
                if (t->type != type || t->step > 200 || t->step < -200) gone[cur] = false;      /* another thing in its place */
                t->type = type; t->z = t->pic_z = z; t->x = x; t->y = y; t->n = 0;
            }
        } else if (a >= CLOUDS && a < CLOUDS + 0x400 && (a & 0x3f) == 2) {                      /* a cloud's turn */
            int c = (int)(a - CLOUDS) >> 6, z = SHARED(a);
            if (z > cloud_z[c]) gone[NTHINGS + c] = false;
            cloud_z[c] = z; cur = NTHINGS + c; cur_spr = m68k_get_reg(NULL, M68K_REG_A4);
        }
        return SHARED(a);
    }
    if (a >= 0x810000 && a < 0x811000) return sprite(a)[(a & 15) >> 1];
    return a >= 0x1c0000 && a < 0x200000 ? 0 : lw_m68k_read16(1, a);
}

void lw_wide_write(u32 a, u16 data, u16 mask)
{
    u16 *p = NULL; a &= 0xfffffe;
    if (a >= 0x100000 && a < 0x140000) {
        u8 *b = side.ram + (a & 0x3ffff); data = lw_wide_aimed(a, data);
        if (mask & 0xff00) b[0] = (u8)(data >> 8);
        if (mask & 0x00ff) b[1] = (u8)data;
    } else if (a >= 0x400000 && a < 0x410000) p = &SHARED(a);
    else if (a >= 0x810000 && a < 0x811000) p = &sprite(a)[(a & 15) >> 1];
    if (p) *p = (u16)((*p & ~mask) | (data & mask));                    /* the rest is not for a second run: video chips, interrupts */
}

/* the program for the second run */
static void change_program(const lw_roms *r)
{
    memcpy(side.program, r->slave, sizeof side.program);
    for (size_t i = 0; i < sizeof limits / sizeof limits[0]; i++) {
        u8 *p = side.program + limits[i].addr;
        if (word(p) == limits[i].rom) set_word(p, limits[i].wide);
    }
    /* The wall in front of a tunnel is a table of parts, 7 on either side of the middle, and that is as wide as 288 columns.
       Here it is 9.  A table: how many parts less one, then for each picture, flip, x, y, colour.  Right and left alternate */
    static const u32 pointer[2] = { 0x1caf8, 0x1cb10 };
    for (int k = 0; k < 2; k++) {
        u32 at = UNUSED + k * 0x100; u8 *p = side.program + pointer[k], *to = side.program + at; u32 from = (u32)word(p) << 16 | word(p + 2);
        if (from > UNUSED || word(side.program + from) != 13) continue;
        memcpy(to, side.program + from, 2 + 14 * 10); set_word(to, 17);
        for (int i = 14; i < 18; i++) { u8 *part = to + 2 + i * 10; memcpy(part, part - 20, 10); set_word(part + 4, (u16)(word(part + 4) + (i & 1 ? -0x200 : 0x200))); }
        set_word(p, (u16)(at >> 16)); set_word(p + 2, (u16)at);
    }
    /* The last wall of the shopping mall in stage 1 has only two parts, a picture and its mirror image, and black beside them.
       Here each comes once more, mirrored at its outer end.  They go first: where the black begins the game takes from the
       last part.  This table has the colour at its start, for all parts */
    static const u8 wall[] = { 0, 8, 0, 1, 0x02, 0xad, 0, 0, 0, 0, 0xfe, 0x80, 0x02, 0xad, 0x80, 0, 0, 0, 0xfe, 0x80 };
    u32 at = UNUSED + 0x200; u8 *p = side.program + 0x1c954, *to = side.program + at;
    if (word(p) == 1 && word(p + 2) == 0xc9f4 && !memcmp(side.program + 0x1c9f4, wall, sizeof wall)) {
        memcpy(to, wall, sizeof wall); memcpy(to + 20, wall + 4, 16); set_word(to + 2, 3);
        set_word(to + 8, (u16)-0x400); set_word(to + 16, 0x400);
        set_word(p, (u16)(at >> 16)); set_word(p + 2, (u16)at);
    }
}

/* the sub CPU is about to build the list */
void lw_wide_rehearse(lw_machine *m)
{
    static bool ready;
    if (!ready) { change_program(m->rom); ready = true; }
    memcpy(side.ram, m->ram_slave, sizeof side.ram); memcpy(side.shared, m->v.c123_vram, sizeof side.shared);
    memcpy(side.sprites, m->v.spriteram + 0x8000, sizeof side.sprites); memset(owner, NOBODY, sizeof owner); cur = -1;
    lw_cpu68k_rehearse();
    nsprites = (s16)word(side.ram + (SPRITES_N & 0x3ffff)) + 1;
    if (nsprites < 0) nsprites = 0;
    if (nsprites > 256) nsprites = 256;
    stage = REAL_RUN;
}

/* it has */
void lw_wide_built(void) { if (stage == REAL_RUN) stage = BUILT; }

static u16 shown[1024][8]; static int nshown;

static void add(const lw_machine *m, const u16 *e, int column0)
{
    int x0, x1;
    if (nshown < 1024 && columns(m, e, column0, 0, &x0, &x1) && (x0 < 0 || x1 > LW_VIS_W)) memcpy(shown[nshown++], e, 16);
}

/* made for the whole width of the windscreen: the holes in it and the splinters it breaks into, and the fire when we are
   hit.  That is drawn twice, in palettes $c0 and $b0, one after the other.  Other fires are not */
static bool on_windscreen(const u16 *e, const u16 *next)
{
    int f = e[0] & 0x7ff, palette = e[6] & 0xff;
    if (f >= 0xc0 && f <= 0xcc) return palette == 0xf0;
    return f >= 0x20 && f <= 0x27 && (palette == 0xb0 || (palette == 0xc0 && next && (next[6] & 0xff) == 0xb0 && !memcmp(e + 2, next + 2, 8)));
}

/* one of the arcade machine's sprites, and the one after it */
static void show(const lw_machine *m, const u16 *e, const u16 *next, int column0)
{
    add(m, e, column0);
    if (!on_windscreen(e, next)) return;
    const u16 *fmt = FORMAT(e); u16 c[8]; int x0, x1;                   /* once more on either side, mirrored at the old edge */
    columns(m, e, column0, 0, &x0, &x1); memcpy(c, e, sizeof c); c[4] ^= 0x8000;
    for (int right = 0; right < 2; right++) {
        if (right ? x1 > LW_VIS_W + LW_WIDE + 40 : x0 < -LW_WIDE - 40) continue;         /* it covers that side already.  The outer 40 columns of the fire are empty */
        c[2] = (u16)(column0 + (right ? 2 * LW_VIS_W : 0) - x1 - first(c[4], fmt[1] >> 4, fmt[2]));
        add(m, c, column0);
    }
}

static bool same(const u16 *a, const u16 *b) { return a[0] == b[0] && !memcmp(a + 2, b + 2, 10); }

/* the sprites for the sides.  ram, pos: sprite RAM and position registers as they are used for this picture */
int lw_wide_sides(const lw_machine *m, const u16 *ram, const u16 *pos, const u16 **table)
{
    const u16 *real[256]; int n = 0, column0 = sext(pos[1], 9) + 0x26, match[256];
    *table = shown[0];
    if (stage == COMPARED) return nshown;                               /* still the same picture */
    for (int i = 0; i < 256; i++) { u16 w = ram[0x1000 + i]; real[n++] = ram + (w & 0xff) * 8; if (w & 0x100) break; }
    nshown = 0;
#define SHOW(i) show(m, real[i], (i) + 1 < n ? real[(i) + 1] : NULL, column0)
    if (stage != BUILT) { for (int i = 0; i < n; i++) SHOW(i); return nshown; }
    stage = COMPARED;

    /* both lists in the order they are drawn, from the last sprite in memory to the first.  match: which real sprite it is, or -1 */
#define SIDE(j) side.sprites[nsprites - 1 - (j)]
#define OWNER(j) owner[nsprites - 1 - (j)]
    static u16 most[257][257];                                          /* sprites in both, from here to the end of each */
    for (int j = nsprites; j >= 0; j--) for (int k = n; k >= 0; k--)
        most[j][k] = j == nsprites || k == n ? 0 : same(SIDE(j), real[k]) ? most[j + 1][k + 1] + 1 : most[j + 1][k] > most[j][k + 1] ? most[j + 1][k] : most[j][k + 1];
    for (int j = 0, k = 0; j < nsprites; j++) {
        while (k < n && !same(SIDE(j), real[k]) && most[j][k + 1] > most[j + 1][k]) k++;
        match[j] = k < n && same(SIDE(j), real[k]) ? k++ : -1;
    }
    /* nor is one an extra that has only got wider (a street across, the black around a tunnel) or moved a little (what
       hits the windscreen shakes with it, and the two runs are not at the same time) */
    for (int j = 0, i = 0; j < nsprites; j++) {
        const u16 *e = SIDE(j); int next = n;
        if (match[j] >= 0) { i = match[j] + 1; continue; }
        for (int k = j + 1; k < nsprites; k++) if (match[k] >= 0) { next = match[k]; break; }
        if (i >= next || real[i][0] != e[0] || real[i][6] != e[6] || ((real[i][4] ^ e[4]) & 0x8000)) continue;
        int dx = (s16)(real[i][2] - e[2]), dy = (s16)(real[i][3] - e[3]);
        if ((dy == 0 && real[i][5] == e[5]) || (dx >= -8 && dx <= 8 && dy >= -8 && dy <= 8)) match[j] = i++;
    }
    /* how many columns of the middle the extra ones take up, from the left and from the right.  Of scenery, what hangs high up
       and is less than a third as tall as the whole does not count, like the sign of a shop: that is cut off there */
    int in[NOBODY + 1][2] = { { 0 } }, tall[NOBODY + 1] = { 0 }; bool real_too[NOBODY + 1] = { false }, away[NOBODY + 1] = { false }; u16 e[8]; int x0, x1;
    int row0 = sext(pos[0], 9) + 0x19; u8 right[256];                   /* 0 it is at the left, 1 at the right, 2 out of sight */
    for (int j = 0; j < nsprites; j++) {
        int o = OWNER(j), h;
        if (match[j] >= 0) { real_too[o] = true; continue; }
        right[j] = o == NOBODY ? 0 : 2;
        if (o == NOBODY || !columns(m, SIDE(j), column0, 0, &x0, &x1) || !(h = seen(m, SIDE(j), row0, 1, &x0, &x1))) continue;
        right[j] = LW_VIS_W - x0 < x1;
        if (h > tall[o]) tall[o] = h;
    }
    for (int j = 0; j < nsprites; j++) {
        int o = OWNER(j), least = o >= SCENERY && o < NTHINGS ? tall[o] / 3 + 1 : 1;
        if (match[j] >= 0 || o == NOBODY || right[j] == 2 || !columns(m, SIDE(j), column0, 0, &x0, &x1) || !seen(m, SIDE(j), row0, least, &x0, &x1)) continue;
        int c = right[j] ? LW_VIS_W - x0 : x1;
        if (c > in[o][right[j]]) in[o][right[j]] = c;
    }
    for (int o = 0; o < NOBODY; o++) {
        int c = in[o][0] > in[o][1] ? in[o][0] : in[o][1];
        bool out = o >= NTHINGS || (o >= SCENERY && things[o].step < 0);        /* smoke, and scenery on its way out */
        away[o] = c > (out ? LW_VIS_W / 3 : 16);
        gone[o] = !real_too[o] && (gone[o] || away[o]);
    }
    int i = 0;
    for (int j = 0; j < nsprites; j++) {
        int o = OWNER(j);
        if (match[j] >= 0) {
            for (; i < match[j]; i++) SHOW(i);
            if ((SIDE(j)[4] & 0x7fff) > (real[i][4] & 0x7fff) + 8) add(m, SIDE(j), column0); else SHOW(i);
            i++;
        } else if (right[j] < 2 && !away[o] && !gone[o]) {
            memcpy(e, SIDE(j), sizeof e);
            if (!real_too[o]) e[2] += (u16)(right[j] ? in[o][1] : -in[o][0]);
            add(m, e, column0);
        }
    }
    for (; i < n; i++) SHOW(i);
#undef SHOW
#undef SIDE
#undef OWNER
    return nshown;
}

static void forget(void) { memset(things, 0, sizeof things); memset(cloud_z, 0, sizeof cloud_z); memset(gone, 0, sizeof gone); stage = NONE; }

/* ---- cockpit (tilemap 3) ----
 * The art takes 38 of the 64 columns.  What belongs beside it goes in the others, in tiles made when the ROMs are loaded,
 * under codes the board has no picture for.
 *
 * Beside the undamaged car that is the outermost pixel column, repeated.  Once the windscreen is broken, the glass left in
 * the frame, the splinters and the dents in the bonnet go on there too.  The two ends of the art fit each other, so on
 * either side comes a strip made of its left end and then its right end, cut where the outline is at the same height at
 * every level of damage.  Towards the ends the art goes down by a few rows.  The strip is level, like the undamaged car's. */
#define COCKPIT    0x3000
#define ROW(i)     ((i) * 0x20)         /* from one row's tiles to the next */
struct art { int row; u16 left, right; };                               /* 4 rows of tiles: first and last of the top one */
static const struct art intact[4] = {
    { 0, 0x4000, 0x4405 }, { 4, 0x4406, 0x4491 }, { 22, 0x4492, 0x451d }, { 26, 0x4340, 0x4745 },
};
static const struct art damaged[] = {
    { 4, 0x4080, 0x4485 },                                              /* glass in the frame */
    { 22, 0x42c0, 0x46c5 }, { 22, 0x4100, 0x4505 }, { 22, 0x4180, 0x4585 }, { 22, 0x4200, 0x4605 },     /* bonnet, from splinters only to crushed */
};
#define DAMAGED    (int)(sizeof damaged / sizeof damaged[0])
#define LEFT_END   34                   /* columns taken from the left end of the art */
#define LINE       21                   /* row of the bonnet's lower edge, which goes down by one every 7 columns */
#define NEW_TILES  0xf000               /* k: which of the above, i: row, side: 0 left, 1 right, c: columns of tiles from the art */
#define EDGE_TILE(k, i, side)       (u16)(NEW_TILES + ((k) * 4 + (i)) * 2 + (side))
#define DAMAGE_TILE(k, i, side, c)  (u16)(NEW_TILES + 0x20 + (((k) * 4 + (i)) * 2 + (side)) * 8 + (c))
#define VENT_TILE(i, side, c)       (u16)(NEW_TILES + 0x20 + DAMAGED * 64 + ((i) * 2 + (side)) * 5 + (c))

/* The dashboard goes on for 40 columns on either side, and there a car has its outer air vents.  They are made like the two in
   the middle, which are the game's own: the same fins and vanes with a knob, the same wheel, here at the end by the door, and
   the same bezel around them.  This is the left one.  It ends 3 columns from the art, 4 rows below the top of the dashboard's
   tiles */
static const char vent[14][34] = {
    "..ettttttttttttttttttttttttttte..",
    ".LmmmmmmmmmmmmmmmmmmmmmmmmmmmmmL.",
    "LlmmeeeemmmKKKKbKKKKbKKKKbKKKKmlL",
    "llmlKKKKdmmKbbbmKbbbmKbbbmKbbbmll",
    "llmlKeeKdmmKKKKmKKKLdKKKKmKKKKmll",
    "llmlKddKdmmKbbbmKbbLdKbbbmKbbbmll",
    "llmlKmmKdmmKKKKmKKKLdKKKKmKKKKmll",
    "llmlKmmKdmmKbbbmKbbLdKbbbmKbbbmll",
    "llmlKddKdmmKKKKmKKKLdKKKKmKKKKmll",
    "mlmlKKKKdmmKbbbmKbbbmKbbbmKbbbmlm",
    "dlmmssssmmmKKKKbKKKKbKKKKbKKKKmld",
    "dmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmd",
    "sddddddddddddddddddddddddddddddds",
    ".sssssssssssssssssssssssssssssss."
};
static int vent_pixel(int side, int from_art, int y)
{
    int x = 35 - from_art; y -= 4;
    if (x < 0 || x > 32 || y < 0 || y > 13) return -1;
    if (side && x >= 3 && x <= 8) x = 11 - x;                   /* the right one is its mirror image, but for the light on the wheel */
    switch (vent[y][x]) {                                       /* colours of the dashboard, from light to black */
    case 'L': return 0x2f; case 'e': return 0x2e; case 't': return 0x2d; case 'l': return 0x30; case 'm': return 0x31;
    case 'd': return 0x32; case 's': return 0x33; case 'b': return 0x29; case 'K': return 0x28;
    default: return -1;
    }
}

/* a tile's place in the picture ROMs, as in video.c */
static int picture(u16 code)
{
    return ((code & 0x07ff) | (code >> 14 & 1) << 11 | (code >> 15 & 1) << 12 | (code >> 11 & 1) << 13 | (code >> 12 & 1) << 14 | (code >> 13 & 1) << 15) * 64;
}

/* pixel x (0-303, near the ends only), y (0-31) of the art; -1: see-through */
static int art_pixel(const lw_roms *r, const struct art *a, int x, int y)
{
    if (y < 0) return -1;
    u16 code = (u16)((x < 152 ? a->left + x / 8 : a->right - 37 + x / 8) + ROW(y / 8));
    return r->chrmask[code * 8 + (y & 7)] & 0x80 >> (x & 7) ? r->chr[picture(code) + (y & 7) * 8 + (x & 7)] : -1;
}

static void set_pixel(lw_roms *r, u16 code, int x, int y, int v)
{
    u8 *mask = &r->chrmask[code * 8 + (y & 7)], bit = (u8)(0x80 >> x);
    *mask = (u8)(v < 0 ? *mask & ~bit : *mask | bit);
    r->chr[picture(code) + (y & 7) * 8 + x] = (u8)(v < 0 ? 0 : v);
}

/* the row where column x of the undamaged art begins (bonnet) or ends (frame) */
static int outline(const lw_roms *r, const struct art *a, int x)
{
    bool frame = art_pixel(r, a, x, 0) >= 0; int y = 1;
    while (y < 31 && (art_pixel(r, a, x, y) >= 0) == frame) y++;
    return y;
}

void lw_wide_art(lw_roms *r)
{
    for (int y = 0; y < 32; y++) for (int side = 0; side < 2; side++) {
        int edge = side ? 303 : 0;
        for (int k = 0; k < 4; k++) for (int x = 0; x < 8; x++)
            set_pixel(r, EDGE_TILE(k, y / 8, side), x, y, art_pixel(r, &intact[k], edge, y));
        if (y < 24) for (int i = 0; i < 40; i++) {              /* columns from the art */
            int v = vent_pixel(side, i, y);
            set_pixel(r, VENT_TILE(y / 8, side, i / 8), side ? i & 7 : 7 - (i & 7), y, v < 0 ? art_pixel(r, &intact[3], edge, y) : v);
        }
        for (int k = 0; k < DAMAGED; k++) {
            bool bonnet = damaged[k].row == 22, below = bonnet && y >= LINE;
            const struct art *was = &intact[bonnet ? 2 : 1];
            int strip = LEFT_END + (bonnet ? 27 : 30);          /* up to the screen on the dashboard, or to the end of a splinter */
            for (int i = 0; i < 64; i++) {                      /* columns from the art */
                int x = side ? i % strip : strip - 1 - i % strip;
                if (x >= LEFT_END) x += 304 - strip;
                int down = below ? ((x < LEFT_END ? x : 303 - x) + 1) / 7 : outline(r, was, edge) - outline(r, was, x);
                int v = art_pixel(r, &damaged[k], x, y - down);
                /* the bonnet is taken as a whole; around it, what the damage did not change is as beside the undamaged car */
                if ((!bonnet || below) && v == art_pixel(r, was, x, y - down)) v = art_pixel(r, was, edge, y);
                set_pixel(r, DAMAGE_TILE(k, y / 8, side, i / 8), side ? i & 7 : 7 - (i & 7), y, v);
            }
        }
    }
}

/* its second row is the same in every stage and at every level of damage */
static bool cockpit_shown(const lw_machine *m)
{
    const u16 *row = m->v.c123_vram + COCKPIT + 64;
    return !(m->v.c123_ctrl[0x13] & 8) && row[0] == 0x4020 && row[37] == 0x4425;
}

/* the sides follow the rows of the art, whatever the game has put there */
static void cockpit_sides(u16 *vram)
{
    for (int k = 0; k < 4; k++) for (int i = 0; i < 4; i++) {
        u16 *row = vram + COCKPIT + (intact[k].row + i) * 64;
        int d = 0; while (d < DAMAGED && (damaged[d].row != intact[k].row || row[0] != damaged[d].left + ROW(i))) d++;
        if (d == DAMAGED && row[0] != intact[k].left + ROW(i)) continue;
        for (int c = 0; c < 13; c++) for (int side = 0; side < 2; side++)
            row[side ? 38 + c : 63 - c] = d < DAMAGED && c < 8 ? DAMAGE_TILE(d, i, side, c) : k == 3 && i < 3 && c < 5 ? VENT_TILE(i, side, c) : EDGE_TILE(k, i, side);
    }
}

/* ---- far hills and skyline (tilemaps 0 and 1) ---- */
static u16 sub_ram(const lw_machine *m, u32 a) { return (u16)(m->ram_slave[a] << 8 | m->ram_slave[a + 1]); }

/* var_map: pointer to the panorama in the sub program ROM (128 columns of 8 tiles); var_src, var_dst: where the
   game will take and put the next column on the right; band: first of the 8 rows in tilemap RAM */
static void fill_panorama(const lw_machine *m, u16 *vram, u32 var_map, u32 var_src, u32 var_dst, int band)
{
    u32 map = (u32)sub_ram(m, var_map) << 16 | sub_ram(m, var_map + 2);
    int src = sub_ram(m, var_src), dst = sub_ram(m, var_dst);
    if (map > sizeof m->rom->slave - 0x800 || (map & 1) || (src & ~0x7f0) || (dst & ~0x7e)) return;
    const u8 *data = m->rom->slave + map;
#define TILE(c, r) ((u16)(data[((src + (c) * 16) & 0x7f0) + (r) * 2] << 8 | data[((src + (c) * 16) & 0x7f0) + (r) * 2 + 1]))
#define CELL(c, r) vram[band + (r) * 64 + ((dst / 2 + (c)) & 63)]
    /* the game's own 40 columns end just before the next one: if they are not there, this is another picture */
    for (int r = 0; r < 8; r++) if (CELL(-1, r) != TILE(-1, r) || CELL(-20, r) != TILE(-20, r) || CELL(-40, r) != TILE(-40, r)) return;
    for (int c = 0; c < 12; c++) for (int r = 0; r < 8; r++) { CELL(c, r) = TILE(c, r); CELL(-41 - c, r) = TILE(-41 - c, r); }
#undef TILE
#undef CELL
}

/* a copy of tilemap RAM with these filled in.  out: $8000 words */
void lw_wide_tilemaps(const lw_machine *m, u16 *out)
{
    memcpy(out, m->v.c123_vram, sizeof m->v.c123_vram);
    cockpit_sides(out);
    /* the ground (tilemap 2).  Where stage 3 is under water, the game only makes water of the columns it shows */
    if (!(((m->v.c123_ctrl[9] & 0x1ff) + 45) & 511)) for (int r = 0; r < 19; r++) {
        u16 *row = out + 0x2000 + r * 64;
        for (int c = 0; c < 7; c++) { row[36 + c] = row[35]; row[63 - c] = row[0]; }
    }
    fill_panorama(m, out, 0x208, 0x196, 0x198, 0x0000 + 31 * 64);
    fill_panorama(m, out, 0x20c, 0x200, 0x202, 0x1000 + 8 * 64);
}

static bool old_scene;          /* the machine was reset, but the scene from before is still in tilemap RAM */

void lw_wide_reset(bool machine_reset) { forget(); old_scene = machine_reset; }

/* called at the top of every frame */
void lw_wide_frame(const lw_machine *m)
{
    bool cockpit = cockpit_shown(m), on = lw_video_margin() > 0 && cockpit && !old_scene;
    if (!cockpit) old_scene = false;
    if (on != lw_wide_on) forget();
    lw_wide_on = on;
}

/* ---- guns ---- */
static s16 aim[2]; static bool aim_valid[2];

void lw_wide_aim(int player, bool valid, double x)
{
    aim_valid[player] = valid;
    aim[player] = (s16)(x < 0 ? x - 0.5 : x + 0.5);
}

/* the sub CPU stores a word in its RAM.  $40905e is set while the game plays back a demo's own aim */
u16 lw_wide_aimed(u32 a, u16 data)
{
    int p = a == 0x100a02 ? 0 : a == 0x100a08 ? 1 : -1, x = (s16)data - 0x26;
    if (p < 0 || !aim_valid[p] || g_lw->v.c123_vram[0x905e >> 1]) return data;
    return (aim[p] < 0 && x < 16) || (aim[p] >= LW_VIS_W && x >= LW_VIS_W - 16) ? (u16)(aim[p] + 0x26) : data;
}
