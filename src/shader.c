/* RetroArch shaders (.slangp), run through librashader with OpenGL.
 *
 * A shader gets a picture of exactly 224 lines, as many as the arcade monitor had, and draws it at the size it has on the
 * screen.  There are two such pictures:
 *   Arcade   the game's own, drawn at 1x: 288x224, at 16:9 384x224
 *   HD       drawn at 10x, then every block of 2x10 pixels becomes one, averaged in linear light: 1440x224, at 16:9 1920x224
 *
 * librashader.dll and the shaders are not part of this project.  tools/build.py puts them next to the game: librashader.dll,
 * and the presets in shaders\slang-shaders.  Any other .slangp in the shaders folder is the player's own and joins the list.
 * If something is missing or does not work, there is no shader, and the game draws its picture as ever.
 */
#include "lw.h"
#include "gl_api.h"
#include "shader.h"
#define LIBRA_RUNTIME_OPENGL
#include "librashader.h"
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the presets ---- */
#define SET "slang-shaders/"        /* where tools/build.py puts them, in the shaders folder */
static const struct preset {
    const char *name, *path, *about;
    struct { const char *name; float flat, curved; } curve[2];      /* what makes the screen flat or curved */
    const char *curved_path;                                        /* or the preset to use instead when it is curved */
    bool arcade, moves, aspect;     /* see shader.h; aspect: has to be told the shape of the picture, in aspect_y */
} presets[] = {
    { "CRT Geom", "crt/crt-geom", "old TV look with visible lines, a bit darker", { { "CURVATURE", 0, 1 } } },
    /* rasterbloom: its picture grows and shrinks a little with the brightness.  Not on the flat screen, where guns aim at it */
    { "CRT Geom Deluxe", "crt/crt-geom-deluxe", "like CRT Geom, with soft glow and light trails", { { "curvature", 0, 1 }, { "rasterbloom", 0, 0.1f } }, .aspect = true },
    { "CRT Royale", "crt/crt-royale", "most detailed old TV look, bright, the heaviest one", { { "geom_mode_runtime", 0, 1 } } },
    { "CRT Guest", "crt/crt-guest-advanced-fast", "like an old arcade screen, but crisp and bright", { { "warpX", 0, 0.03f }, { "warpY", 0, 0.04f } } },
    { "CRT Lottes", "crt/crt-lottes", "old arcade screen, soft and glowing, a bit darker", { { "warpX", 0, 0.031f }, { "warpY", 0, 0.041f } } },
    { "CRT Light", "crt/zfast-crt", "thin dark lines, easy on slow graphics cards", .curved_path = "crt/zfast-crt-curvature" },
    { "CRT Newpixie", "crt/newpixie-crt", "worn-out old TV, blurry, with double images", { { "curvature", 0.0001f, 2 } }, .moves = true },
    { "Scanlines", "scanlines/scanline-fract", "sharp pixels with simple dark lines" },
    { "Bilinear", "bilinear", "soft and slightly blurry, no lines", .arcade = true },
    { "Sharp bilinear", "pixel-art-scaling/sharp-bilinear", "clean square pixels, all the same size", .arcade = true },
    { "xBRZ", "edge-smoothing/xbrz/xbrz-freescale-multipass", "redraws jagged outlines as smooth lines, like a cartoon", .arcade = true },
    { "ScaleFX", "edge-smoothing/scalefx/scalefx", "smooths jagged outlines, edges stay crisp", .arcade = true },
};
#define BUILT_IN (int)(sizeof presets / sizeof presets[0])

/* the player's own: every other .slangp in the shaders folder */
static struct own { char file[260], name[40]; } *own;
static int nown, own_room;

static char base[1024];
static void *(*getproc)(const char *name);

static const struct preset *built_in(int i) { return i >= 1 && i <= BUILT_IN ? &presets[i - 1] : NULL; }

int shd_count(void) { return 1 + BUILT_IN + nown; }
const char *shd_id(int i) { const struct preset *p = built_in(i); return p ? p->path : i > 0 && i < shd_count() ? own[i - 1 - BUILT_IN].file : "off"; }
const char *shd_name(int i) { const struct preset *p = built_in(i); return p ? p->name : i > 0 && i < shd_count() ? own[i - 1 - BUILT_IN].name : "Off"; }
const char *shd_about(int i) { const struct preset *p = built_in(i); return p ? p->about : i > 0 && i < shd_count() ? "your own preset" : "the picture as the game draws it"; }
bool shd_arcade_only(int i) { const struct preset *p = built_in(i); return p && p->arcade; }
bool shd_has_curve(int i) { const struct preset *p = built_in(i); return p && (p->curve[0].name || p->curved_path); }
bool shd_own(int i) { return i > BUILT_IN && i < shd_count(); }
bool shd_moves(int i) { const struct preset *p = built_in(i); return p && p->moves; }

int shd_find(const char *id)
{
    for (int i = 0; i < shd_count(); i++) if (!strcmp(shd_id(i), id)) return i;
    return -1;
}

#ifdef _WIN32
/* paths are UTF-8 here, Windows wants UTF-16 */
static void widen(wchar_t *out, int n, const char *s) { if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n)) out[0] = 0; }

/* folder: inside the shaders folder, "" or ending with a slash */
static void scan_folder(const char *folder, int depth)
{
    char what[1400]; wchar_t w[1400]; WIN32_FIND_DATAW d;
    snprintf(what, sizeof what, "%sshaders/%s*", base, folder); widen(w, 1400, what);
    HANDLE h = FindFirstFileW(w, &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        char name[800], file[1100];
        if (d.cFileName[0] == '.' || !WideCharToMultiByte(CP_UTF8, 0, d.cFileName, -1, name, sizeof name, NULL, NULL)) continue;
        int len = snprintf(file, sizeof file, "%s%s", folder, name);
        if (len >= (int)sizeof own[0].file - 1) continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { strcat(file, "/"); if (depth < 16) scan_folder(file, depth + 1); continue; }
        if (len < 7 || _stricmp(file + len - 7, ".slangp")) continue;
        bool known = false;
        for (int i = 0; i < BUILT_IN; i++) for (int k = 0; k < 2; k++) {
            const char *p = k ? presets[i].curved_path : presets[i].path; char full[200];
            if (p) { snprintf(full, sizeof full, SET "%s.slangp", p); known |= !_stricmp(full, file); }
        }
        if (known) continue;
        if (nown == own_room) { void *more = realloc(own, (own_room + 256) * sizeof *own); if (!more) break; own = more; own_room += 256; }
        struct own *o = &own[nown++]; const char *stem = strrchr(file, '/');
        memcpy(o->file, file, len + 1);
        snprintf(o->name, sizeof o->name, "%.*s", (int)strlen(stem ? stem + 1 : file) - 7, stem ? stem + 1 : file);
    } while (FindNextFileW(h, &d));
    FindClose(h);
}
static int by_name(const void *a, const void *b) { return _stricmp(((const struct own *)a)->file, ((const struct own *)b)->file); }
#endif

void shd_scan(void)
{
    nown = 0;
#ifdef _WIN32
    scan_folder("", 0);
    if (nown) qsort(own, nown, sizeof own[0], by_name);
#endif
}

/* a text file in the shaders folder; mode NULL: delete it */
static FILE *text_file(const char *name, const char *mode)
{
    char path[1100]; snprintf(path, sizeof path, "%sshaders/%s", base, name);
#ifdef _WIN32
    wchar_t w[1100], m[4]; widen(w, 1100, path);
    if (!mode) { _wremove(w); return NULL; }
    widen(m, 4, mode); return _wfopen(w, m);
#else
    return mode ? fopen(path, mode) : (remove(path), NULL);
#endif
}

/* A faulty shader can end the game, or hang the graphics driver until the PC has to be switched off.  So its name is in this file while it
   is loaded and while it draws its first picture.  If the file is still there at the next start, that shader stays off */
#define LOADING "loading.txt"
static char suspect[sizeof own[0].file];

/* While HDR is on, the game outlives a restart of the graphics driver.  Then the shader that is new must not be loaded once more */
static char newest[sizeof own[0].file]; static bool restarted, hung;
bool shd_hung(void) { return hung; }

static void note_loading(const char *id)        /* NULL: it is done */
{
    FILE *f = text_file(LOADING, id ? "w" : NULL);
    if (!f) return;
    fprintf(f, "%s\n", id); fflush(f);
#ifdef _WIN32
    _commit(_fileno(f));                        /* not only in Windows' memory */
#endif
    fclose(f);
}

void shd_init(const char *base_dir, void *(*gp)(const char *name))
{
    snprintf(base, sizeof base, "%s", base_dir); getproc = gp;
    FILE *f = text_file(LOADING, "r");
    if (f) { if (!fgets(suspect, sizeof suspect, f)) suspect[0] = 0; suspect[strcspn(suspect, "\r\n")] = 0; fclose(f); note_loading(NULL); }
    shd_scan();
}

/* ---- what goes wrong ---- */
static char problem[200];
const char *shd_problem(void) { return problem; }

static bool fail(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vsnprintf(problem, sizeof problem, fmt, ap); va_end(ap);
    return false;
}

/* ---- librashader ---- */
#define LIBRA(X) X(instance_abi_version) X(error_write) X(error_free) X(error_free_string) X(preset_create_with_options) \
    X(gl_filter_chain_create) X(gl_filter_chain_frame) X(gl_filter_chain_set_param) X(gl_filter_chain_free)
#define DECLARE(name) static PFN_libra_##name p_##name;
LIBRA(DECLARE)
#undef DECLARE

static libra_gl_filter_chain_t chain;

/* an error from librashader, or NULL.  What it says is long and for programmers, so it goes into shaders\error.txt */
static bool failed(const char *what, libra_error_t e)
{
    if (!e) return false;
    char *text = NULL; p_error_write(e, &text);
    FILE *f = text_file("error.txt", "w");
    if (f) { fprintf(f, "%s\n%s\n", what, text ? text : "unknown error"); fclose(f); }
    fail("%s does not work%s", what, f ? ": see shaders/error.txt" : "");
    if (text) p_error_free_string(&text);
    p_error_free(&e);
    return true;
}

static bool open_library(void)
{
#ifdef _WIN32
    static HMODULE dll;
    if (dll) return true;
    char path[1100]; wchar_t w[1100];
    snprintf(path, sizeof path, "%slibrashader.dll", base);
    for (char *c = path; *c; c++) if (*c == '/') *c = '\\';
    widen(w, 1100, path);
    if (GetFileAttributesW(w) == INVALID_FILE_ATTRIBUTES) return fail("librashader.dll is missing");
    HMODULE h = LoadLibraryExW(w, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!h) {
        DWORD e = GetLastError();
        if (e != ERROR_MOD_NOT_FOUND) return fail("librashader.dll cannot be loaded (error %lu)", (unsigned long)e);
        return fail("librashader.dll needs %s", !GetModuleHandleA("D3DX9_43.dll") && !LoadLibraryA("D3DX9_43.dll") ? "D3DX9_43.dll (DirectX runtime of June 2010)" : "the Visual C++ runtime");
    }
#define FETCH(name) if (!(p_##name = (PFN_libra_##name)(void (*)(void))GetProcAddress(h, "libra_" #name))) { FreeLibrary(h); return fail("librashader.dll is the wrong version"); }
    LIBRA(FETCH)
#undef FETCH
    if (p_instance_abi_version() != LIBRASHADER_CURRENT_ABI) { FreeLibrary(h); return fail("librashader.dll is the wrong version"); }
    dll = h;
    return true;
#else
    return fail("shaders are only there on Windows");
#endif
}

/* librashader reads the game's picture with filters for a picture with smaller copies of itself (mipmaps), and everything comes out black
   if it neither has them nor says so.  Most presets must not get any: in a small window they would read one of them, with 112 lines.
   The few that want them (mipmap_input0) have librashader make them, just before the first pass.  So shd_draw allows none, and this
   allows them again at that moment */
static void (LWGL_APIENTRY *real_generate)(GLenum);
static void LWGL_APIENTRY generate(GLenum type) { glTexParameteri(type, GL_TEXTURE_MAX_LEVEL, 1000); real_generate(type); }

static const void *LWGL_APIENTRY gl_for_librashader(const char *name)
{
    void *f = getproc(name);
    if (!f || strcmp(name, "glGenerateMipmap")) return f;
    real_generate = (void (LWGL_APIENTRY *)(GLenum))f;
    return (const void *)generate;
}

/* After any call of librashader that draws or loads.  It puts back what it switches on and off, but leaves its sampler objects
   bound.  They would take the place of the filters of the game's own textures, and integer textures then read as nothing */
static void tidy(void)
{
    static GLint units;
    if (!units) { glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &units); if (units < 16) units = 16; }
    for (GLint i = 0; i < units; i++) glBindSampler((GLuint)i, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glUseProgram(0);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE); glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_FRAMEBUFFER_SRGB);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

static char loaded[300];            /* the file the chain was made from */
static char loaded_id[sizeof own[0].file];
static const struct preset *cur;    /* NULL: one of the player's own */
static bool redraw;
static size_t pictures;

static void unload(void)
{
    if (chain) { libra_error_t e = p_gl_filter_chain_free(&chain); if (e) p_error_free(&e); tidy(); }
    chain = NULL; loaded[0] = 0;
}

static void set(const char *name, float value)
{
    libra_error_t e = p_gl_filter_chain_set_param(&chain, name, value);
    if (e) p_error_free(&e);
}

bool shd_load(int i, bool curved)
{
    problem[0] = 0;
    bool ended = suspect[0] && !strcmp(suspect, shd_id(i));
    suspect[0] = 0;                             /* only at the start: picked in the menu, it gets another chance */
    hung = ended && restarted; restarted = false;
    if (hung) { unload(); note_loading(NULL); return fail("%s made the graphics driver restart", shd_name(i)); }
    if (ended) { unload(); return fail("%s ended the game last time", shd_name(i)); }
    if (i <= 0 || i >= shd_count()) { unload(); return i == 0 || fail("there is no such preset in the shaders folder"); }
    char file[300]; const struct preset *p = built_in(i);
    if (p) snprintf(file, sizeof file, SET "%s.slangp", curved && p->curved_path ? p->curved_path : p->path);
    else snprintf(file, sizeof file, "%s", own[i - 1 - BUILT_IN].file);
    if (!chain || strcmp(file, loaded)) {
        unload();
        if (!getproc) return fail("shaders need OpenGL 3.3");
        if (!getproc("glTexStorage2D")) return fail("shaders need a newer graphics driver");
        if (!open_library()) return false;
        char path[1400]; snprintf(path, sizeof path, "%sshaders/%s", base, file);
#ifdef _WIN32
        wchar_t w[1400]; widen(w, 1400, path);
        if (GetFileAttributesW(w) == INVALID_FILE_ATTRIBUTES) return fail("shaders/%s is missing", file);
#endif
        libra_shader_preset_t preset = NULL;
        /* its cache in %LOCALAPPDATA% grows with every load, by up to 1 MB, and only CRT Royale would load faster with it, by 0.2 s */
        filter_chain_gl_opt_t opt = { .version = LIBRASHADER_CURRENT_VERSION, .glsl_version = 330, .disable_cache = true };
        note_loading(shd_id(i)); snprintf(newest, sizeof newest, "%s", shd_id(i));
        bool bad = failed(shd_name(i), p_preset_create_with_options(path, NULL, NULL, &preset))
                || failed(shd_name(i), p_gl_filter_chain_create(&preset, gl_for_librashader, &opt, &chain));
        if (!lwgl_lost()) note_loading(NULL);
        tidy();
        if (bad) { chain = NULL; return false; }
        snprintf(loaded, sizeof loaded, "%s", file); snprintf(loaded_id, sizeof loaded_id, "%s", shd_id(i)); pictures = 0;
    }
    cur = p; redraw = true;
    for (int k = 0; p && k < 2; k++) if (p->curve[k].name) set(p->curve[k].name, curved ? p->curve[k].curved : p->curve[k].flat);
    return true;
}

/* ---- the HD picture ---- */
static const char *vs_src =
"#version 330 core\n"
"const vec2 pos[4] = vec2[4](vec2(-1.0,-1.0), vec2(1.0,-1.0), vec2(-1.0,1.0), vec2(1.0,1.0));\n"
"void main() { gl_Position = vec4(pos[gl_VertexID], 0.0, 1.0); }\n";
static const char *fs_src =
"#version 330 core\n"
"uniform sampler2D tex; uniform int lines;\n"       /* a block: 2 wide, this many high */
"out vec4 frag;\n"
"void main() {\n"
"  ivec2 at = ivec2(gl_FragCoord.xy) * ivec2(2, lines); vec3 sum = vec3(0.0);\n"
"  for (int y = 0; y < lines; y++) for (int x = 0; x < 2; x++) sum += pow(texelFetch(tex, at + ivec2(x, y), 0).rgb, vec3(2.4));\n"
"  frag = vec4(pow(sum / float(2 * lines), vec3(1.0 / 2.4)), 1.0);\n"
"}\n";

#define GL_RGBA16F 0x881A
struct picture { GLuint tex; int w, h; GLint format; };
static struct picture hd, out;          /* for the shader, and from it */
static GLuint hd_prog, hd_vao, fbo;

static void target(struct picture *p, int w, int h, GLint format)
{
    if (p->tex && p->w == w && p->h == h && p->format == format) return;
    if (!p->tex) glGenTextures(1, &p->tex);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, p->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    p->w = w; p->h = h; p->format = format;
}

static void draw_into(GLuint tex)
{
    if (!fbo) glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
}

/* w x h pixels, h a multiple of 224, become w/2 x 224 */
static GLuint average(GLuint tex, int w, int h)
{
    if (!hd_prog) {
        GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER), p = glCreateProgram(); GLint ok = 0;
        glShaderSource(v, 1, &vs_src, NULL); glCompileShader(v); glShaderSource(f, 1, &fs_src, NULL); glCompileShader(f);
        glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { fail("the HD picture cannot be made"); unload(); return 0; }
        hd_prog = p; glGenVertexArrays(1, &hd_vao);
    }
    target(&hd, w / 2, LW_VIS_H, GL_RGBA8);
    draw_into(hd.tex);
    glViewport(0, 0, hd.w, hd.h); glDisable(GL_BLEND);
    glUseProgram(hd_prog); glBindVertexArray(hd_vao);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);      /* it has one level only, and nothing else can be read then */
    glUniform1i(glGetUniformLocation(hd_prog, "tex"), 0); glUniform1i(glGetUniformLocation(hd_prog, "lines"), h / LW_VIS_H);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return hd.tex;
}

unsigned shd_draw(unsigned tex, int w, int h, bool fresh, int out_w, int out_h, float aspect_y, bool hdr)
{
    static int lw, lh; static float aspect; GLint format = hdr ? GL_RGBA16F : GL_RGBA8;
    if (!chain || w < 1 || h < 1) return 0;
    if (out_w < 1 || out_h < 1) return out.tex;     /* minimised */
    if (!fresh && !redraw && out.tex && out.w == out_w && out.h == out_h && out.format == format && aspect == aspect_y) return out.tex;

    if (cur && cur->aspect) set("aspect_y", aspect_y);
    aspect = aspect_y;
    if (h > LW_VIS_H) { tex = average(tex, w, h); w /= 2; h = LW_VIS_H; if (!tex) return 0; }
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);      /* see generate() */
    /* some build on the picture before, and the first one is black then.  While the game stands still, as in the menu, no other
       would follow: so after a change they get the same picture a few times */
    int runs = !pictures || w != lw || h != lh || out_w != out.w || out_h != out.h ? 4 : 1;
    lw = w; lh = h;
    target(&out, out_w, out_h, format);
    bool first = !pictures;
    if (first) { note_loading(loaded_id); draw_into(out.tex); glClearColor(1, 0, 1, 0.5f); glClear(GL_COLOR_BUFFER_BIT); glBindFramebuffer(GL_FRAMEBUFFER, 0); }      /* no shader leaves this */

    libra_image_gl_t from = { tex, GL_RGBA8, (u32)w, (u32)h }, to = { out.tex, (u32)format, (u32)out_w, (u32)out_h };
    frame_gl_opt_t opt = { .version = LIBRASHADER_CURRENT_VERSION, .frame_direction = 1, .total_subframes = 1, .current_subframe = 1,
                           .aspect_ratio = (float)out_w / (float)out_h, .frames_per_second = (float)LW_FPS, .frametime_delta = 16, .brightness_nits = 200 };
    bool bad = false;
    while (runs-- && !bad) bad = failed("this shader", p_gl_filter_chain_frame(&chain, pictures++, from, to, NULL, NULL, &opt));
    if (first && !bad) {
        /* A preset without a single shader, for example with a misspelled first line, draws nothing and reports nothing.
           Reading a pixel also waits until the graphics card has really done it */
        u8 px[4] = { 0 }; draw_into(out.tex); glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        if (px[0] == 255 && !px[1] && px[2] == 255 && (px[3] == 127 || px[3] == 128)) bad = !fail("there is no shader in this preset");
    }
    if (first && !lwgl_lost()) note_loading(NULL);
    if (pictures > 60) newest[0] = 0;
    tidy();
    redraw = false;
    if (bad && !lwgl_lost()) unload();      /* or all of OpenGL is gone: shd_lost */
    return bad ? 0 : out.tex;
}

void shd_lost(bool gone, bool blame)
{
    if (gone) {
        chain = NULL; loaded[0] = 0; restarted = blame && newest[0];
        if (restarted) snprintf(suspect, sizeof suspect, "%s", newest);
    } else unload();
    hd = out = (struct picture){ 0 }; hd_prog = hd_vao = fbo = 0;
}

void shd_close(void) { unload(); }
