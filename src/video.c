/* Lucky & Wild video: C123 tilemaps, C169 ROZ, C45 road, C355 sprites, C116 palette.
 * Layer behaviour follows MAME (namco_c123tmap.cpp, namco_c169roz.cpp, namco_c45road.cpp,
 * namco_c355spr.cpp, namcos2_v.cpp; BSD-3-Clause).
 *
 * Everything is rendered straight into an output buffer at native*scale.  At scale 1 the
 * result matches the arcade pixel for pixel; at higher scales the tilemaps stay sharp
 * pixel art while the road, ROZ layer and zoomed sprites are resampled at the higher
 * resolution, which removes their stair-stepping.
 */
#include "lw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define PEN_BLACK 0x2000       /* not BLACK_PEN: windows.h has one of its own, and from there on that one counted */

static int S = 1;              /* scale factor */
static int M;                  /* 16:9: extra native columns on each side of the output (0 at 4:3) */
static int W;                  /* how many of them this frame uses: M while driving, else 0 (black sides) */
static int OW, OH;             /* output size */
static u32 *frame;             /* ARGB output */
static int last_line;          /* next native line to render */
static int threads_wanted = 1;

/* ---------------- sprites (latched at vblank) ---------------- */
typedef struct {
    s16 x, y, w, h;            /* native screen rectangle */
    u32 dx, dy;                /* 16.16 source step per native pixel */
    u16 code;
    u16 pal;                   /* color * 256 */
    u8 pri, flipx, flipy;
    s16 cx0, cx1, cy0, cy1;    /* clip (native, inclusive) */
} spr_tile;

#define MAX_TILES 8192
static spr_tile tiles[MAX_TILES];
static int ntiles, tiles_W;    /* tiles_W: W when the list was made */
/* per native line: list of tile indices, in draw order */
static u16 *line_tiles[LW_VIS_H];
static int line_count[LW_VIS_H], line_cap[LW_VIS_H];

static inline s32 sext(s32 v, int bits) { s32 m = 1 << (bits - 1); v &= (1 << bits) - 1; return (v ^ m) - m; }

static void add_line_tile(int line, int idx)
{
    if (line_count[line] == line_cap[line]) {
        line_cap[line] = line_cap[line] ? line_cap[line] * 2 : 64;
        line_tiles[line] = realloc(line_tiles[line], sizeof(u16) * line_cap[line]);
    }
    line_tiles[line][line_count[line]++] = (u16)idx;
}

/* sprite RAM and position registers as latched at the last vblank */
static u16 spr_latch[0x10000], spr_latch_pos[4];

int lw_hide_crosshair;

/* the sprites of a list, as far as they are in columns left to right */
static void add_sprites(const u16 *table, const u16 *list, int left, int right)
{
    const u16 *ram = spr_latch;
    const u16 *clipt = ram + 0x2400 / 2;
    const u16 *format = ram + 0x4000 / 2;
    const u16 *tilet = ram + 0x8000 / 2;

    int xscroll = sext(spr_latch_pos[1], 9) + 0x26;
    int yscroll = sext(spr_latch_pos[0], 9) + 0x19;
    int bits = table == ram ? 11 : 15, longest = table == ram ? 0x3ff : 0x7fff;    /* of a position, of a size.  Those made for the sides are not for the video chip */

    for (int i = 0; i < 256; i++) {
        u16 which = list[i];
        int s = which & 0xff;
        const u16 *e = &table[s * 8];
        u16 palette = e[6];
        int pri = (palette >> 4) & 0xf;
        int fmt = e[0] & 0x7ff;
        /* gun crosshairs (found by moving the guns): formats 0/1 (Lucky/Wild) and the
           small 0x98-0x9b variants, always drawn with palette word 0x05d0 */
        if (lw_hide_crosshair && palette == 0x05d0 && (fmt <= 1 || (fmt >= 0x98 && fmt <= 0x9b))) {
            if (which & 0x100) break;
            continue;
        }
        u16 offset = e[1];
        int hpos = e[2], vpos = e[3];
        u16 hsize = e[4], vsize = e[5];
        hpos -= xscroll; vpos -= yscroll;
        int ce = (palette >> 8) & 0xf;
        int cx0 = (s16)clipt[ce * 4 + 0] - xscroll, cx1 = (s16)clipt[ce * 4 + 1] - xscroll;
        int cy0 = clipt[ce * 4 + 2] - yscroll, cy1 = clipt[ce * 4 + 3] - yscroll;
        if (W) {
            if (cx0 < LW_VIS_W && cx1 >= 0) {     /* clip windows that reach the picture's edge follow it outwards */
                if (cx0 <= 0 && cx0 > -W) cx0 = -W;
                if (cx1 >= LW_VIS_W - 1 && cx1 < LW_VIS_W - 1 + W) cx1 = LW_VIS_W - 1 + W;
            }
            if (cx0 < left) cx0 = left;
            if (cx1 > right) cx1 = right;
        }
        hpos = sext(hpos, bits);
        vpos = sext(vpos, bits);
        int tile_index = format[fmt * 4 + 0];
        u16 f = format[fmt * 4 + 1];
        int dx = format[fmt * 4 + 2] & 0x1ff, dy = format[fmt * 4 + 3] & 0x1ff;
        int num_cols = (f >> 4) & 0xf, num_rows = f & 0xf;
        if (!num_cols) num_cols = 16;
        if (!num_rows) num_rows = 16;
        bool flipx = hsize & 0x8000, flipy = vsize & 0x8000;
        hsize &= longest; vsize &= longest;
        if (hsize && vsize) {
            u32 zoomx = ((u32)hsize << 16) / (num_cols * 16);
            s32 dxz = (s32)(((dx & 0xff) * zoomx + 0x8000) >> 16); if (dx & 0x100) dxz = -dxz;
            hpos += flipx ? dxz : -dxz;
            u32 zoomy = ((u32)vsize << 16) / (num_rows * 16);
            s32 dyz = (s32)(((dy & 0xff) * zoomy + 0x8000) >> 16); if (dy & 0x100) dyz = -dyz;
            vpos += flipy ? dyz : -dyz;

            u32 src_h_rem = num_rows * 16, scr_h_rem = vsize;
            int y = vpos;
            for (int row = 0; row < num_rows; row++) {
                int th = (int)(16 * scr_h_rem / src_h_rem);
                u32 zy = (scr_h_rem << 16) / src_h_rem;
                if (flipy) y -= th;
                u32 src_w_rem = num_cols * 16, scr_w_rem = hsize;
                int x = hpos;
                for (int col = 0; col < num_cols; col++) {
                    int tw = (int)(16 * scr_w_rem / src_w_rem);
                    u32 zx = (scr_w_rem << 16) / src_w_rem;
                    if (flipx) x -= tw;
                    u16 t = tilet[tile_index++ & 0x7fff];
                    if (!(t & 0x8000) && ntiles < MAX_TILES) {
                        int sw = (int)((zx * 16 + 0x8000) >> 16);
                        int sh = (int)((zy * 16 + 0x8000) >> 16);
                        if (sw > 0 && sh > 0 && (!W || (x <= cx1 && x + sw > cx0))) {
                            spr_tile *st = &tiles[ntiles];
                            st->x = (s16)x; st->y = (s16)y; st->w = (s16)sw; st->h = (s16)sh;
                            st->dx = (16u << 16) / sw; st->dy = (16u << 16) / sh;
                            st->code = (u16)(t + offset);
                            st->pal = (u16)((palette & 15) * 256);
                            st->pri = (u8)pri; st->flipx = flipx; st->flipy = flipy;
                            st->cx0 = (s16)cx0; st->cx1 = (s16)cx1; st->cy0 = (s16)cy0; st->cy1 = (s16)cy1;
                            int ly0 = y < cy0 ? cy0 : y, ly1 = y + sh - 1 > cy1 ? cy1 : y + sh - 1;
                            if (ly0 < 0) ly0 = 0;
                            if (ly1 > LW_VIS_H - 1) ly1 = LW_VIS_H - 1;
                            for (int l = ly0; l <= ly1; l++) add_line_tile(l, ntiles);
                            ntiles++;
                        }
                    }
                    if (!flipx) x += tw;
                    scr_w_rem -= tw; src_w_rem -= 16;
                }
                if (!flipy) y += th;
                scr_h_rem -= th; src_h_rem -= 16;
            }
        }
        if (which & 0x100) break;
    }
}

static void build_sprites(lw_machine *m)
{
    ntiles = 0; tiles_W = W;
    memset(line_count, 0, sizeof line_count);
    add_sprites(spr_latch, spr_latch + 0x2000 / 2, 0, LW_VIS_W - 1);
    if (!W) return;
    const u16 *table; u16 list[256]; int n = lw_wide_sides(m, spr_latch, spr_latch_pos, &table);     /* 16:9: the sides have sprites of their own */
    for (; n > 0; n -= 256, table += 256 * 8) {
        for (int i = 0; i < 256; i++) list[i] = (u16)(i | (i == n - 1 || i == 255) << 8);
        add_sprites(table, list, -W, -1); add_sprites(table, list, LW_VIS_W, LW_VIS_W - 1 + W);
    }
}

/* ---------------- per-line compositing ---------------- */
typedef struct {
    u16 *pen; u8 *pri; u16 *spr;
    u16 c123[6][LW_VIS_W + 2 * LW_WIDE];   /* native-resolution tilemap pens, 0xffff = transparent; column 0 is at LW_WIDE */
} rowbuf;

#define SOLID_TILE 0x07ef      /* plain tile the full-screen "damage" flash is made of */

static u16 side_vram[0x8000];  /* 16:9: the tilemaps for the sides */

/* the picture's clip window (columns).  A scene opens from the middle, STEP more columns on each side every frame, and
   at 16:9 it carries on like that until the sides are open too */
#define STEP 18
static int side_open;          /* how many columns of each side are */

static void widen_window(int *x0, int *x1)
{
    if (*x0 < 0) *x0 = 0;
    if (*x1 > LW_VIS_W - 1) *x1 = LW_VIS_W - 1;
    if (W && *x0 == 0 && *x1 == LW_VIS_W - 1) { *x0 = -side_open; *x1 += side_open; }
}

/* tilemap pens for one native line (tilemaps are pixel art: no resampling needed) */
static void c123_line(lw_machine *m, rowbuf *rb, int yn, int xn0, int xn1, u8 *layer_pri)
{
    const u16 *ctrl = m->v.c123_ctrl;
    const u8 *chr = m->rom->chr, *mask = m->rom->chrmask;
    for (int i = 0; i < 6; i++) {
        u16 c = ctrl[0x10 + i];
        layer_pri[i] = (c & 8) ? 0xff : (u8)(c & 7);
        if (c & 8) continue;
        u16 *out = rb->c123[i] + LW_WIDE;
        int palbase = 0x1000 + ((ctrl[0x18 + i] & 7) << 8);
        int ty, base, cols, sx_add;
        if (i < 4) {
            static const int adj[4] = { 4, 2, 1, 0 };
            int scrollx = ctrl[i * 4 + 1] & 0x1ff, scrolly = ctrl[i * 4 + 3] & 0x1ff;
            ty = (yn + scrolly + 24) & 511;
            base = i * 0x1000; cols = 64;
            sx_add = scrollx + 44 + adj[i];
        } else {
            ty = yn; base = (i == 4 ? 0x4000 : 0x4400) + 8; cols = 36; sx_add = 0;
        }
        const u16 *vram = m->v.c123_vram + base + (ty >> 3) * cols;
        int py = ty & 7;
        bool flash = i == 4 && vram[0] == SOLID_TILE && vram[35] == SOLID_TILE;
        for (int xn = xn0; xn <= xn1; xn++) {
            int tx = xn + sx_add;
            if (i < 4) tx &= 511;
            const u16 *row = vram;
            if ((unsigned)xn >= LW_VIS_W) {               /* 16:9 */
                row = side_vram + (vram - m->v.c123_vram);
                if (i > 3) {                              /* the fixed tilemaps are only 36 tiles wide */
                    if (!flash) { out[xn] = 0xffff; continue; }
                    tx = xn & 7;
                }
            }
            u16 code = row[tx >> 3];
            int px = tx & 7;
            if (!(mask[code * 8 + py] & (0x80 >> px))) { out[xn] = 0xffff; continue; }
            /* bitswap<16>(code, 13,12,11,15,14,10..0) */
            int t = (code & 0x07ff) | (((code >> 14) & 1) << 11) | (((code >> 15) & 1) << 12)
                  | (((code >> 11) & 1) << 13) | (((code >> 12) & 1) << 14) | (((code >> 13) & 1) << 15);
            out[xn] = (u16)(palbase + chr[(t * 64 + py * 8 + px) & 0x3fffff]);
        }
    }
}

static inline int roz_pixel(lw_machine *m, u32 xpos, u32 ypos, u8 *out)
{
    int col = xpos >> 4, row = ypos >> 4;
    int ti = ((col & 0x80) << 8) | ((row & 0xff) << 7) | (col & 0x7f);
    u16 code = m->v.roz_vram[ti & 0x7fff] & 0x3fff;
    int px = xpos & 15, py = ypos & 15;
    if (!(m->rom->rozmask[code * 32 + py * 2 + (px >> 3)] & (0x80 >> (px & 7)))) return 0;
    int mangle = (code & 0x1ff) | (((code >> 12) & 1) << 9) | (((code >> 13) & 1) << 10);
    switch ((code >> 9) & 7) {
    case 0: mangle += 0x1c00; break;
    case 1: mangle |= 0x0800; break;
    default: break;
    }
    *out = m->rom->roz[((mangle & 0x3fff) * 256 + py * 16 + px) & 0x3fffff];
    return 1;
}

typedef struct {
    int wrap, size, color, priority, left, top, scanline, enabled, stay;    /* stay: 16:9, see widen_windscreen */
    s64 startx, starty, incxx, incxy, incyx, incyy;
} roz_params;

static void roz_unpack(const u16 *src, roz_params *p)
{
    const int xoff = 36, yoff = 3;
    u16 t = src[1];
    p->wrap = !(t & 0x0800);
    p->size = 512 << ((t & 0x0300) >> 8);
    p->color = (t & 0xf) * 256;
    p->priority = (t & 0xf0) >> 4; p->stay = 0;
    s32 v;
    t = src[2]; p->left = (t & 0x7000) >> 3; v = (t & 0x8000) ? (s16)(t | 0xf000) : (t & 0x0fff); p->incxx = v;
    t = src[3]; p->top = (t & 0x7000) >> 3;  v = (t & 0x8000) ? (s16)(t | 0xf000) : (t & 0x0fff); p->incxy = v;
    t = src[4]; v = (t & 0x8000) ? (s16)(t | 0xf000) : (t & 0x0fff); p->incyx = v;
    t = src[5]; v = (t & 0x8000) ? (s16)(t | 0xf000) : (t & 0x0fff); p->incyy = v;
    p->startx = (s64)(s16)src[6] << 4;
    p->starty = (s64)(s16)src[7] << 4;
    p->startx += xoff * p->incxx + yoff * p->incyx;
    p->starty += xoff * p->incxy + yoff * p->incyy;
    p->startx <<= 8; p->starty <<= 8;
    p->incxx <<= 8; p->incxy <<= 8; p->incyx <<= 8; p->incyy <<= 8;
}

/* 16:9: the breaking windscreen.  In the map are two pictures of 288 columns, next to each other: the cracks, which go on
   mirrored at the sides, and a white flash with the outline of the windscreen, which goes on at its edges.
   stay: -1 the cracks, else the flash and where it begins.
   The game shows either from its third column on, so its last two columns are already the first two of the next picture: a
   white line that is hidden behind the rim of the arcade monitor.  At 16:9 it would be in plain sight, so the sides begin
   there, two columns early.  This and two things in tunnels (lw_video_render_lines) are all that is different in the middle */
static void widen_windscreen(roz_params *p)
{
    int picture = ((int)(p->startx >> 16) + LW_VIS_W / 2) / LW_VIS_W;
    p->stay = picture ? picture * LW_VIS_W : -1;
}

/* 16 extra fraction bits so stepping by inc/S stays exact enough at any scale */
#define FX 16
static void draw_roz_row(lw_machine *m, rowbuf *rb, int Y, const roz_params *p, int prival, int clx0, int clx1)
{
    s64 bx = p->startx * S + (p->scanline ? (s64)(Y % S) * p->incyx : (s64)Y * p->incyx);
    s64 by = p->starty * S + (p->scanline ? (s64)(Y % S) * p->incyy : (s64)Y * p->incyy);
    int a0 = clx0 < 0 ? 0 : clx0;     /* step from here so the middle 288 columns are the same at any width */
    s64 sxx = (p->incxx << FX) / S, sxy = (p->incxy << FX) / S;
    s64 cx = ((bx + (s64)a0 * p->incxx) << FX) / S + (clx0 - a0) * sxx;
    s64 cy = ((by + (s64)a0 * p->incxy) << FX) / S + (clx0 - a0) * sxy;
    u32 size_mask = (u32)p->size - 1;
    u16 *pen = rb->pen + M * S; u8 *pri = rb->pri + M * S;
    for (int X = clx0; X <= clx1; X++, cx += sxx, cy += sxy) {
        s32 ix = (s32)(cx >> (FX + 16)), iy = (s32)(cy >> (FX + 16));
        if (p->stay && (X < 0 || X >= (LW_VIS_W - 2) * S)) {
            if (p->stay < 0) ix = (X < 0 ? 3 : 575) - ix;
            else ix = ix < p->stay ? p->stay : ix > p->stay + LW_VIS_W - 1 ? p->stay + LW_VIS_W - 1 : ix;
        }
        u32 xpos, ypos;
        if (p->wrap) {
            if (p->scanline) { xpos = (u32)ix & 0xfff; ypos = (u32)iy & 0xfff; }
            else { xpos = (((u32)ix & size_mask) + p->left) & 0xfff; ypos = (((u32)iy & size_mask) + p->top) & 0xfff; }
        } else {
            u32 wx = (u32)ix & 0xfff, wy = (u32)iy & 0xfff;
            u32 x1 = p->left + p->size, y1 = p->top + p->size;
            bool inx = x1 <= 0x1000 ? (wx >= (u32)p->left && wx < x1) : (wx >= (u32)p->left || wx < x1 - 0x1000);
            bool iny = y1 <= 0x1000 ? (wy >= (u32)p->top && wy < y1) : (wy >= (u32)p->top || wy < y1 - 0x1000);
            if (!inx || !iny) continue;
            xpos = wx; ypos = wy;
        }
        u8 pix;
        if (roz_pixel(m, xpos, ypos, &pix)) { pen[X] = (u16)(pix + p->color); pri[X] = (u8)prival; }
    }
}

static void roz_line_params(lw_machine *m, int yn, roz_params out[2])
{
    bool scanline_mode = m->v.roz_ctrl[0] == 0x8000;
    for (int which = 1; which >= 0; which--) {
        roz_params *p = &out[which];
        p->enabled = 0;
        const u16 *src = &m->v.roz_ctrl[which * 8];
        if (src[1] & 0x8000) continue;
        if (which == 1 && scanline_mode) {
            int offs = (yn >> 3) * 0x100 + (yn & 7) * 0x10 + 0xe080;
            const u16 *ls = &m->v.roz_vram[(offs / 2) & 0x7fff];
            if (ls[1] & 0x8000) continue;
            roz_unpack(ls, p); p->scanline = 1;
        } else { roz_unpack(src, p); p->scanline = 0; }
        if (W && p->priority == 15) widen_windscreen(p);
        p->enabled = 1;
    }
}

typedef struct { int enabled, pri, sx0, numpixels; u32 sourcey, dsourcex; } road_line;

static void road_line_params(lw_machine *m, int yn, road_line *r)
{
    const u16 *line = &m->v.road[0xfd00];
    r->enabled = 0;
    int screenx = line[yn + 15];
    u32 zoomx = line[0x200 + yn + 15] & 0x3ff;
    if (!zoomx) return;
    u32 dsourcex = (1024u << 16) / zoomx;
    if (!dsourcex) return;
    r->pri = (screenx & 0xf000) >> 12;
    r->sourcey = (line[0x100 + yn + 15] + line[0x1ff]) & 8191;
    r->dsourcex = dsourcex;
    r->sx0 = sext(screenx & 0xfff, 12) - 72;
    r->numpixels = (int)((44u * 16 << 16) / dsourcex);
    r->enabled = 1;
}

static void draw_road_row(lw_machine *m, rowbuf *rb, const road_line *r, int clx0, int clx1)
{
    int X0 = r->sx0 * S, X1 = (r->sx0 + r->numpixels) * S - 1;
    if (X0 < clx0) X0 = clx0;
    if (X1 > clx1) X1 = clx1;
    if (X0 > X1) return;
    const u16 *tmap = m->v.road + ((r->sourcey >> 4) & 511) * 64;
    const u16 *tiles = m->v.road + 0x8000 + (r->sourcey & 15) * 2;
    const u8 *clut = m->rom->roadclut;
    int a0 = X0 < 0 ? 0 : X0;
    s64 step = ((s64)r->dsourcex << 8) / S, acc = ((s64)(a0 - r->sx0 * S) * r->dsourcex << 8) / S + (X0 - a0) * step;
    u16 *pen = rb->pen + M * S; u8 *pri = rb->pri + M * S;
    for (int X = X0; X <= X1; X++, acc += step) {
        u32 sx = (u32)(acc >> 24) & 1023;
        u16 te = tmap[sx >> 4];
        u16 w = tiles[(te & 0x3ff) * 32 + ((sx & 15) >> 3)];
        int b = 7 - (sx & 7);
        int pix = (((w >> (8 + b)) & 1) << 1) | ((w >> b) & 1);
        pen[X] = (u16)(0xf00 | clut[((te >> 10) * 4 + pix) & 0xff]);
        pri[X] = (u8)r->pri;
    }
}

static void draw_sprites_row(lw_machine *m, rowbuf *rb, int Y, int clx0, int clx1)
{
    int yn = Y / S;
    u16 *spr = rb->spr + M * S;
    for (int X = clx0; X <= clx1; X++) spr[X] = 0xffff;
    int n = line_count[yn];
    if (!n) return;
    const u8 *gfx = m->rom->spr;
    for (int k = 0; k < n; k++) {
        const spr_tile *t = &tiles[line_tiles[yn][k]];
        s64 oy = (s64)Y - (s64)t->y * S;
        if (oy < 0 || oy >= (s64)t->h * S) continue;
        if (yn < t->cy0 || yn > t->cy1) continue;
        int srow = (int)((oy * t->dy / S) >> 16);
        if (t->flipy) srow = 15 - srow;
        if (srow < 0 || srow > 15) continue;
        const u8 *src = gfx + ((u32)(t->code & 0x3fff) * 256) + srow * 16;
        int X0 = t->x * S, X1 = (t->x + t->w) * S - 1;
        int cl0 = t->cx0 * S, cl1 = (t->cx1 + 1) * S - 1;
        if (X0 < cl0) X0 = cl0;
        if (X1 > cl1) X1 = cl1;
        if (X0 < clx0) X0 = clx0;
        if (X1 > clx1) X1 = clx1;
        if (X0 > X1) continue;
        u16 col = (u16)((t->pri << 12) | t->pal);
        int a0 = X0 < 0 ? 0 : X0;
        s64 step = ((s64)t->dx << 8) / S, acc = ((s64)(a0 - t->x * S) * t->dx << 8) / S + (X0 - a0) * step;
        if (!t->flipx) {
            for (int X = X0; X <= X1; X++, acc += step) {
                u8 c = src[(acc >> 24) & 15];
                if (c != 0xff) spr[X] = (u16)(col + c) | (u16)(t->pri << 12);
            }
        } else {
            for (int X = X0; X <= X1; X++, acc += step) {
                u8 c = src[15 - ((acc >> 24) & 15)];
                if (c != 0xff) spr[X] = (u16)(col + c) | (u16)(t->pri << 12);
            }
        }
    }
}

static u32 palette_rgb[0x2001];

/* draw order item */
typedef struct { u8 kind, idx, pri; } layer_item;  /* kind 0 c123, 1 road, 2 roz */

static void render_line(lw_machine *m, int yn, int Y0, int Y1, rowbuf *rb)
{
    int cminx = m->v.c116_regs[0] - 0x4a, cmaxx = m->v.c116_regs[1] - 0x4a - 1;
    int cminy = m->v.c116_regs[2] - 0x21, cmaxy = m->v.c116_regs[3] - 0x21 - 1;
    widen_window(&cminx, &cmaxx);
    bool visible = yn >= cminy && yn <= cmaxy && cminx <= cmaxx;
    u32 black = palette_rgb[PEN_BLACK];
    if (!visible) {
        for (int Y = Y0; Y < Y1; Y++) { u32 *out = frame + (size_t)Y * OW; for (int X = 0; X < OW; X++) out[X] = black; }
        return;
    }
    int clx0 = cminx * S, clx1 = (cmaxx + 1) * S - 1;

    /* per-line state */
    u8 c123_pri[6];
    c123_line(m, rb, yn, cminx, cmaxx, c123_pri);
    road_line road; road_line_params(m, yn, &road);
    roz_params roz[2]; roz_line_params(m, yn, roz);

    layer_item items[16]; int ni = 0;
    for (int pri = 0; pri < 16; pri++) {
        if (!(pri & 1)) for (int i = 0; i < 6; i++) if (c123_pri[i] == pri / 2) items[ni++] = (layer_item){ 0, (u8)i, (u8)pri };
        if (road.enabled && road.pri == pri) items[ni++] = (layer_item){ 1, 0, (u8)pri };
        for (int w = 1; w >= 0; w--) if (roz[w].enabled && roz[w].priority == pri) items[ni++] = (layer_item){ 2, (u8)w, (u8)pri };
    }

    for (int Y = Y0; Y < Y1; Y++) {
        u16 *pen = rb->pen + M * S; u8 *pri = rb->pri + M * S;
        for (int X = 0; X < OW; X++) { rb->pen[X] = PEN_BLACK; rb->pri[X] = 0; }
        for (int k = 0; k < ni; k++) {
            layer_item *it = &items[k];
            if (it->kind == 0) {
                const u16 *src = rb->c123[it->idx] + LW_WIDE;
                for (int xn = cminx; xn <= cmaxx; xn++) {
                    u16 v = src[xn];
                    if (v == 0xffff) continue;
                    int X = xn * S;
                    for (int s = 0; s < S; s++) { pen[X + s] = v; pri[X + s] = it->pri; }
                }
            } else if (it->kind == 1) draw_road_row(m, rb, &road, clx0, clx1);
            else draw_roz_row(m, rb, Y, &roz[it->idx], it->pri, clx0, clx1);
        }
        draw_sprites_row(m, rb, Y, clx0, clx1);
        u16 *spr = rb->spr + M * S;
        for (int X = clx0; X <= clx1; X++) {
            u16 s = spr[X];
            if (s == 0xffff) continue;
            int srcpri = s >> 12;
            u16 c = s & 0xfff;
            if (pri[X] <= srcpri && (c & 0xff) != 0xff) {
                if (c == 0xffe) pen[X] |= 0x800;
                else pen[X] = c;
                pri[X] = (u8)srcpri;
            }
        }
        u32 *out = frame + (size_t)Y * OW;
        for (int X = 0; X < OW; X++) { u16 pn = rb->pen[X]; out[X] = palette_rgb[pn >= PEN_BLACK ? PEN_BLACK : pn]; }
    }
}

/* ---------------- threading ---------------- */
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

typedef struct { lw_machine *m; int y0, y1; rowbuf rb; } job_t;   /* y0..y1 native lines */
static void render_native_lines(lw_machine *m, int y0, int y1, rowbuf *rb)
{
    for (int yn = y0; yn < y1; yn++) render_line(m, yn, yn * S, (yn + 1) * S, rb);
}

#define MAX_THREADS 16
static job_t jobs[MAX_THREADS];
static int nthreads = 1;
#ifdef _WIN32
static HANDLE th[MAX_THREADS], ev_go[MAX_THREADS], ev_done[MAX_THREADS];
static volatile LONG quit_threads;
static DWORD WINAPI worker(LPVOID arg)
{
    int i = (int)(intptr_t)arg;
    for (;;) {
        WaitForSingleObject(ev_go[i], INFINITE);
        if (quit_threads) return 0;
        render_native_lines(jobs[i].m, jobs[i].y0, jobs[i].y1, &jobs[i].rb);
        SetEvent(ev_done[i]);
    }
}
#else
static pthread_t th[MAX_THREADS];
static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv_go = PTHREAD_COND_INITIALIZER, cv_done = PTHREAD_COND_INITIALIZER;
static int gen, pending;
static void *worker(void *arg)
{
    int i = (int)(intptr_t)arg, seen = 0;
    for (;;) {
        pthread_mutex_lock(&mtx);
        while (gen == seen) pthread_cond_wait(&cv_go, &mtx);
        seen = gen;
        pthread_mutex_unlock(&mtx);
        render_native_lines(jobs[i].m, jobs[i].y0, jobs[i].y1, &jobs[i].rb);
        pthread_mutex_lock(&mtx);
        if (--pending == 0) pthread_cond_signal(&cv_done);
        pthread_mutex_unlock(&mtx);
    }
    return NULL;
}
#endif

static void alloc_rowbufs(void)
{
    for (int i = 0; i < MAX_THREADS; i++) {
        free(jobs[i].rb.pen); free(jobs[i].rb.pri); free(jobs[i].rb.spr);
        if (!jobs[i].rb.c123[0]) {}
        jobs[i].rb.pen = calloc(OW, sizeof(u16));
        jobs[i].rb.pri = calloc(OW, 1);
        jobs[i].rb.spr = calloc(OW, sizeof(u16));
    }
}

void lw_video_set_threads(int n)
{
    if (n < 1) n = 1;
    if (n > MAX_THREADS) n = MAX_THREADS;
    threads_wanted = n;
}

static void start_threads(void)
{
    static bool started;
    if (started) return;
    started = true;
    nthreads = threads_wanted;
    for (int i = 1; i < nthreads; i++) {
#ifdef _WIN32
        ev_go[i] = CreateEvent(NULL, FALSE, FALSE, NULL);
        ev_done[i] = CreateEvent(NULL, FALSE, FALSE, NULL);
        th[i] = CreateThread(NULL, 0, worker, (LPVOID)(intptr_t)i, 0, NULL);
#else
        pthread_create(&th[i], NULL, worker, (void *)(intptr_t)i);
#endif
    }
}

static void render_rows_parallel(lw_machine *m, int Y0, int Y1)
{
    int rows = Y1 - Y0;
    if (rows <= 0) return;
    int n = nthreads;
    if (rows < n * 2) n = rows < 2 ? 1 : rows / 2;
    if (n < 1) n = 1;
    for (int i = 0; i < n; i++) {
        jobs[i].m = m;
        jobs[i].y0 = Y0 + rows * i / n;
        jobs[i].y1 = Y0 + rows * (i + 1) / n;
    }
    if (n == 1) { render_native_lines(m, Y0, Y1, &jobs[0].rb); return; }
#ifdef _WIN32
    for (int i = 1; i < n; i++) SetEvent(ev_go[i]);
    render_native_lines(m, jobs[0].y0, jobs[0].y1, &jobs[0].rb);
    for (int i = 1; i < n; i++) WaitForSingleObject(ev_done[i], INFINITE);
#else
    /* threads 1..n-1 work; any extra threads get an empty range */
    for (int i = n; i < nthreads; i++) { jobs[i].y0 = jobs[i].y1 = 0; }
    pthread_mutex_lock(&mtx);
    pending = nthreads - 1; gen++;
    pthread_cond_broadcast(&cv_go);
    pthread_mutex_unlock(&mtx);
    render_native_lines(m, jobs[0].y0, jobs[0].y1, &jobs[0].rb);
    pthread_mutex_lock(&mtx);
    while (pending) pthread_cond_wait(&cv_done, &mtx);
    pthread_mutex_unlock(&mtx);
#endif
}

/* ---------------- GPU renderer support ----------------
 * In GPU mode the CPU gathers what the shader needs: per-line register state and the
 * order of the layers (at the same moments the CPU renderer would draw), and at vblank
 * a copy of video RAM, the palette and the sprite tiles that were live during the
 * frame, sorted into columns of 16 pixels. */
#include "gpu_frame.h"
static int gpu_mode;
static lw_gpu_frame gpu_buf[2], *gpu_cur = &gpu_buf[0];       /* the frame that is being made */
static const lw_gpu_frame *gpu_done;                          /* the last whole one, in the other buffer.  NULL: there is none yet */

void lw_video_set_gpu(int on) { gpu_mode = on; }
int lw_video_gpu(void) { return gpu_mode; }

static void gpu_capture_line(lw_machine *m, int yn)
{
    s32 *L = gpu_cur->line[yn];
    memset(L, 0, sizeof(s32) * LW_GPU_LINE_INTS);
    int cminx = m->v.c116_regs[0] - 0x4a, cmaxx = m->v.c116_regs[1] - 0x4a - 1;
    int cminy = m->v.c116_regs[2] - 0x21, cmaxy = m->v.c116_regs[3] - 0x21 - 1;
    widen_window(&cminx, &cmaxx);
    bool visible = yn >= cminy && yn <= cmaxy && cminx <= cmaxx;
    L[0] = cminx; L[1] = cmaxx; L[2] = visible;
    const u16 *ctrl = m->v.c123_ctrl;
    for (int i = 0; i < 6; i++) {
        s32 *T = &L[4 + i * 4];
        u16 c = ctrl[0x10 + i];
        if (c & 8) { T[0] = 255; continue; }
        T[0] = c & 7;
        T[1] = 0x1000 + ((ctrl[0x18 + i] & 7) << 8);
        int ty, base, cols, sx_add;
        if (i < 4) {
            static const int adj[4] = { 4, 2, 1, 0 };
            ty = (yn + (ctrl[i * 4 + 3] & 0x1ff) + 24) & 511;
            base = i * 0x1000; cols = 64; sx_add = (ctrl[i * 4 + 1] & 0x1ff) + 44 + adj[i];
        } else { ty = yn; base = (i == 4 ? 0x4000 : 0x4400) + 8; cols = 36; sx_add = 0; }
        T[2] = sx_add;
        const u16 *vram = m->v.c123_vram + base + (ty >> 3) * cols;
        bool flash = i == 4 && vram[0] == SOLID_TILE && vram[35] == SOLID_TILE;
        T[3] = (base + (ty >> 3) * cols) | ((ty & 7) << 16) | ((i < 4) << 20) | (flash << 21);
    }
    road_line road; road_line_params(m, yn, &road);
    s32 *R = &L[28];
    R[0] = road.enabled; R[1] = road.pri; R[2] = road.sx0; R[3] = road.numpixels;
    R[4] = (s32)road.sourcey; R[5] = (s32)road.dsourcex;
    roz_params roz[2]; roz_line_params(m, yn, roz);
    for (int w = 0; w < 2; w++) {
        s32 *Z = &L[36 + w * 16];
        roz_params *p = &roz[w];
        Z[0] = p->enabled; Z[1] = p->wrap | (p->scanline << 1); Z[2] = p->size; Z[3] = p->color;
        Z[4] = p->priority; Z[5] = p->left; Z[6] = p->top; Z[7] = p->stay;
        Z[8] = (s32)p->startx; Z[9] = (s32)p->starty; Z[10] = (s32)p->incxx; Z[11] = (s32)p->incxy;
        Z[12] = (s32)p->incyx; Z[13] = (s32)p->incyy;
    }
    /* the layers of this line from front to back, the other way round than items[] in render_line.  A byte each:
       priority << 4 | layer (0-5 tilemaps, 6 road, 7 ROZ 1, 8 ROZ 0), and 0xff for no more */
    u8 order[12]; int n = 0;
    for (int pri = 15; pri >= 0; pri--) {
        for (int w = 0; w < 2; w++) if (roz[w].enabled && roz[w].priority == pri) order[n++] = (u8)(pri << 4 | (8 - w));
        if (road.enabled && road.pri == pri) order[n++] = (u8)(pri << 4 | 6);
        if (!(pri & 1)) for (int i = 5; i >= 0; i--) if (L[4 + i * 4] == pri / 2) order[n++] = (u8)(pri << 4 | i);
    }
    memset(order + n, 0xff, sizeof order - n);
    memcpy(&L[3], order, 4); memcpy(&L[34], order + 4, 8);      /* in numbers that were free */
}

/* Which sprite tiles are in which columns of a line, so that the shader looks at these only.  line_tiles has them for the
   whole line; the order stays */
static void gpu_sprite_cells(lw_gpu_frame *f)
{
    static u8 first[MAX_TILES], last[MAX_TILES];      /* the columns a tile is in; first > last: none */
    for (int t = 0; t < ntiles; t++) {
        int x0 = (s16)f->tiles[t][0], x1 = f->tiles[t][0] >> 16;
        if (x0 < -M) x0 = -M;
        if (x1 > LW_VIS_W - 1 + M) x1 = LW_VIS_W - 1 + M;
        first[t] = (u8)(x0 > x1 ? 1 : (x0 + LW_WIDE) >> 4); last[t] = (u8)(x0 > x1 ? 0 : (x1 + LW_WIDE) >> 4);
    }
    int all = 0, n = 0;
    for (int y = 0; y < LW_VIS_H; y++) for (int k = 0; k < line_count[y]; k++) { int t = line_tiles[y][k]; all += last[t] - first[t] + 1; }
    for (int y = 0; y < LW_VIS_H; y++) {
        const u16 *list = line_tiles[y]; int count = line_count[y], at[LW_GPU_COLS] = { 0 };
        if (all > LW_GPU_MAX_IDX) {       /* too many (the game needs at most three fifths): every column gets the list of the whole line, which only takes longer.  If even those do not fit, the lowest lines lose sprites */
            if (count > LW_GPU_MAX_IDX - n) count = LW_GPU_MAX_IDX - n;
            for (int c = 0; c < LW_GPU_COLS; c++) { f->cell[y][c][0] = n; f->cell[y][c][1] = count; }
            for (int k = 0; k < count; k++) f->idx[n++] = list[k];
            continue;
        }
        for (int k = 0; k < count; k++) for (int c = first[list[k]]; c <= last[list[k]]; c++) at[c]++;
        for (int c = 0; c < LW_GPU_COLS; c++) { int len = at[c]; f->cell[y][c][0] = at[c] = n; f->cell[y][c][1] = len; n += len; }
        for (int k = 0; k < count; k++) for (int c = first[list[k]]; c <= last[list[k]]; c++) f->idx[at[c]++] = list[k];
    }
    f->nidx = n;
}

static s32 pair(int a, int b) { return (s32)(((u32)a & 0xffff) | (u32)b << 16); }

static void gpu_vblank(lw_machine *m)
{
    lw_gpu_frame *f = gpu_cur;
    /* sprite list that was drawn during this frame */
    f->ntiles = ntiles;
    for (int t = 0; t < ntiles; t++) {
        const spr_tile *st = &tiles[t];
        s32 *T = f->tiles[t];
        /* what its clip window leaves of it: columns x0 to x1, lines y0 to y1 */
        int x0 = st->x > st->cx0 ? st->x : st->cx0, x1 = st->x + st->w - 1 < st->cx1 ? st->x + st->w - 1 : st->cx1;
        int y0 = st->y > st->cy0 ? st->y : st->cy0, y1 = st->y + st->h - 1 < st->cy1 ? st->y + st->h - 1 : st->cy1;
        T[0] = pair(x0, x1); T[1] = pair(y0, y1); T[2] = pair(st->x, st->y);
        T[3] = (st->code & 0x3fff) | (st->pal >> 8) << 14 | st->pri << 18 | st->flipx << 22 | st->flipy << 23;
        T[4] = (s32)st->dx; T[5] = (s32)st->dy; T[6] = T[7] = 0;
    }
    gpu_sprite_cells(f);
    memcpy(f->c123_vram[0], m->v.c123_vram, sizeof f->c123_vram[0]);
    if (W) lw_wide_tilemaps(m, f->c123_vram[1]);
    memcpy(f->roz_vram, m->v.roz_vram, sizeof f->roz_vram);
    memcpy(f->road, m->v.road, sizeof f->road);
    for (int i = 0; i < 0x2000; i++) f->palette[i] = palette_rgb[i];
    f->palette[0x2000] = 0xff000000u;
    gpu_done = f; gpu_cur = &gpu_buf[f == &gpu_buf[0]];       /* the next frame goes into the other one */
}

const lw_gpu_frame *lw_video_gpu_frame(void) { return gpu_done; }

/* ---------------- public ---------------- */
void lw_video_init(void)
{
    lw_video_set_scale(1);
}

void lw_video_set_scale(int scale)
{
    if (scale < 1) scale = 1;
    if (scale > 10) scale = 10;
    S = scale;
    OW = (LW_VIS_W + 2 * M) * S; OH = LW_VIS_H * S;
    free(frame);
    frame = calloc((size_t)OW * OH, 4);
    alloc_rowbufs();
}

int lw_video_scale(void) { return S; }

void lw_video_set_wide(int on) { M = on ? LW_WIDE : 0; W = lw_wide_on ? M : 0; lw_video_set_scale(S); }
int lw_video_margin(void) { return M; }

static void update_palette(lw_machine *m)
{
    for (int i = 0; i < 0x2000; i++)
        palette_rgb[i] = 0xff000000u | (u32)m->v.pal_r[i] << 16 | (u32)m->v.pal_g[i] << 8 | m->v.pal_b[i];
    palette_rgb[PEN_BLACK] = 0xff000000u;
}

void lw_video_begin_frame(lw_machine *m)
{
    if (!W) side_open = M;
    W = lw_wide_on ? M : 0;
    bool full = m->v.c116_regs[0] <= 0x4a && m->v.c116_regs[1] >= 0x4a + LW_VIS_W;
    side_open = !full ? 0 : side_open + STEP < M ? side_open + STEP : M;
    if (W != tiles_W) build_sprites(m);           /* another picture format, or a state was loaded */
    last_line = 0;
    start_threads();
}

/* is the ground (tilemap 2) one black tile across the picture in this line? */
static bool black_ground(const lw_machine *m, int yn)
{
    const u16 *ctrl = m->v.c123_ctrl; int ty = (yn + (ctrl[11] & 0x1ff) + 24) & 511;
    const u16 *row = m->v.c123_vram + 0x2000 + (ty >> 3) * 64; u16 code = row[0];
    for (int c = 1; c < 36; c++) if (row[c] != code) return false;
    int t = (code & 0x07ff) | (code >> 14 & 1) << 11 | (code >> 15 & 1) << 12 | (code >> 11 & 1) << 13 | (code >> 12 & 1) << 14 | (code >> 13 & 1) << 15;
    int pen = 0x1000 + ((ctrl[0x1a] & 7) << 8) + m->rom->chr[t * 64 + (ty & 7) * 8];
    return (m->rom->chrmask[code * 8 + (ty & 7)] & 0x80) && !(m->v.pal_r[pen] | m->v.pal_g[pen] | m->v.pal_b[pen]);
}

/* is the dark of a tunnel in this line, behind the ground? */
static bool dark_behind(int yn)
{
    for (int k = 0; k < line_count[yn]; k++) if (tiles[line_tiles[yn][k]].pri == 3 && tiles[line_tiles[yn][k]].pal == 0x700) return true;
    return false;
}

void lw_video_render_lines(lw_machine *m, int y0, int y1)
{
    (void)y0;
    if (y1 > LW_VIS_H) y1 = LW_VIS_H;
    if (y1 <= last_line) return;
    /* 16:9: all through a tunnel the black ground ends at row 167.  On the arcade screen the bonnet hides what is below, but for
       a corner at times.  At the sides it lies lower, and the sky would show above it.  So from there on the ground gets the
       scroll it has when the end of the tunnel is in sight: black down to row 207 */
    bool low = W && y1 > 168 && (m->v.c123_ctrl[11] & 0x1ff) == 0x88 && black_ground(m, 167);
    if (low && last_line < 168) lw_video_render_lines(m, y0, 168);
    /* 16:9: in a tunnel a raster interrupt makes the ground black, but one line late, now and then two or three.  By then the
       dark above has ended, and the ground of the world outside shows, as a thin bright line across the tunnel.  So those
       lines are drawn again, with the black ground */
    static u16 ground;
    int row = (last_line + 23 + ground) & 511;                    /* of the tilemap, in the line drawn last; the ground begins at 0 */
    if (W && row < 128 && last_line > 4 && m->v.c123_ctrl[11] != ground && black_ground(m, last_line - 1)) {
        int late = 1;
        while (late < 4 && late <= row && dark_behind(last_line - 1 - late)) late++;
        last_line -= late;
    }
    ground = m->v.c123_ctrl[11];
    if (low) m->v.c123_ctrl[11] = 0x260;
    update_palette(m);
    if (W && gpu_mode != 1) lw_wide_tilemaps(m, side_vram);       /* the graphics card gets them in gpu_vblank */
    if (gpu_mode) { for (int y = last_line; y < y1; y++) gpu_capture_line(m, y); }
    else render_rows_parallel(m, last_line, y1);
    m->v.c123_ctrl[11] = ground;
    last_line = y1;
}

void lw_video_vblank(lw_machine *m)
{
    lw_video_render_lines(m, last_line, LW_VIS_H);
    if (gpu_mode) gpu_vblank(m);
    memcpy(spr_latch, m->v.spriteram, sizeof spr_latch);
    memcpy(spr_latch_pos, m->v.spr_position, sizeof spr_latch_pos);
    build_sprites(m);
}

void lw_video_state(lw_ser *s, lw_machine *m)
{
    LW_SER(s, spr_latch); LW_SER(s, spr_latch_pos);
    if (!s->saving) lw_wide_reset(false);
    if (!s->saving && !s->error) build_sprites(m);
}

const u32 *lw_video_frame(int *w, int *h) { *w = OW; *h = OH; return frame; }
