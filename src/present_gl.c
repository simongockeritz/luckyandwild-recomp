/* OpenGL presentation: game image (from the CPU or GPU renderer, or a shader), Sinden
 * border, menu rectangles and text. */
#include "lw.h"
#include "gl_api.h"
#include "font.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static const char *vs =
"#version 330 core\n"
"uniform vec4 uRect;   /* x,y,w,h in pixels, origin top-left */\n"
"uniform vec4 uUV;     /* u0,v0,u1,v1 */\n"
"uniform vec4 uView;\n"
"out vec2 vUV;\n"
"const vec2 c[4] = vec2[4](vec2(0.0,0.0), vec2(1.0,0.0), vec2(0.0,1.0), vec2(1.0,1.0));\n"
"void main() {\n"
"  vec2 p = uRect.xy + c[gl_VertexID] * uRect.zw;\n"
"  gl_Position = vec4(p.x / uView.x * 2.0 - 1.0, 1.0 - p.y / uView.y * 2.0, 0.0, 1.0);\n"
"  vUV = mix(uUV.xy, uUV.zw, c[gl_VertexID]);\n"
"}\n";

static const char *fs =
"#version 330 core\n"
"in vec2 vUV; out vec4 frag;\n"
"uniform sampler2D uTex; uniform int uMode; uniform vec4 uColor;\n"
"void main() {\n"
"  if (uMode == 2) { frag = uColor; return; }\n"
"  vec4 t = texture(uTex, vUV);\n"
"  if (uMode == 1) { frag = vec4(uColor.rgb, uColor.a * t.r); return; }\n"
"  frag = vec4(t.rgb, 1.0);\n"
"}\n";

static GLuint prog, vao, font_tex, cpu_tex;
static int cpu_w, cpu_h, view_w, view_h;
static GLint u_rect, u_uv, u_view, u_mode, u_color, u_tex;

static GLuint sh(GLenum t, const char *src)
{
    GLuint s = glCreateShader(t); glShaderSource(s, 1, &src, NULL); glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok); return ok ? s : 0;
}

int glp_init(void)
{
    GLuint v = sh(GL_VERTEX_SHADER, vs), f = sh(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    prog = glCreateProgram(); glAttachShader(prog, v); glAttachShader(prog, f); glLinkProgram(prog);
    GLint ok; glGetProgramiv(prog, GL_LINK_STATUS, &ok); if (!ok) return 0;
    glGenVertexArrays(1, &vao);
    u_rect = glGetUniformLocation(prog, "uRect"); u_uv = glGetUniformLocation(prog, "uUV");
    u_view = glGetUniformLocation(prog, "uView"); u_mode = glGetUniformLocation(prog, "uMode");
    u_color = glGetUniformLocation(prog, "uColor"); u_tex = glGetUniformLocation(prog, "uTex");
    cpu_tex = 0;
    /* font atlas */
    int gw = 9, gh = 16;
    u8 *px = calloc(95 * gw * gh, 1);
    for (int c = 0; c < 95; c++)
        for (int y = 0; y < gh; y++)
            for (int x = 0; x < gw; x++)
                if (font9x16[c][y] & (1 << (8 - x))) px[y * 95 * gw + c * gw + x] = 255;
    glGenTextures(1, &font_tex); glBindTexture(GL_TEXTURE_2D, font_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 95 * gw, gh, 0, GL_RED, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    free(px);
    return glGetError() == GL_NO_ERROR;
}

/* go on, after something else has drawn */
void glp_resume(void)
{
    glUseProgram(prog);
    glBindVertexArray(vao);
    glUniform4f(glGetUniformLocation(prog, "uView"), (float)view_w, (float)view_h, 0, 0);
    { GLint l = u_view; (void)l; }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(u_tex, 0);
}

/* fbo: where to, 0 = the window */
void glp_begin(unsigned fbo, int w, int h)
{
    view_w = w; view_h = h;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glp_resume();
}

static void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1)
{
    glUniform4f(u_rect, x, y, w, h);
    glUniform4f(u_uv, u0, v0, u1, v1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void glp_fill(int x, int y, int w, int h, u32 argb)
{
    glUniform1i(u_mode, 2);
    glUniform4f(u_color, ((argb >> 16) & 255) / 255.f, ((argb >> 8) & 255) / 255.f, (argb & 255) / 255.f, (argb >> 24) / 255.f);
    quad((float)x, (float)y, (float)w, (float)h, 0, 0, 1, 1);
}

void glp_rect_outline(int x, int y, int w, int h, u32 argb)
{
    glp_fill(x, y, w, 1, argb); glp_fill(x, y + h - 1, w, 1, argb);
    glp_fill(x, y, 1, h, argb); glp_fill(x + w - 1, y, 1, h, argb);
}

void glp_text(int x, int y, int scale, u32 rgb, const char *s)
{
    glBindTexture(GL_TEXTURE_2D, font_tex);
    glUniform1i(u_mode, 1);
    glUniform4f(u_color, ((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1);
    float aw = 95 * 9;
    for (; *s; s++) {
        int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?';
        quad((float)x, (float)y, 9.f * scale, 16.f * scale, (c - 32) * 9 / aw, 0, (c - 32 + 1) * 9 / aw, 1);
        x += 9 * scale;
    }
}

/* draw a game image texture; flip_v for GPU (GL bottom-up) output */
void glp_game(unsigned tex, int x, int y, int w, int h, bool flip_v, bool smooth)
{
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glUniform1i(u_mode, 0);
    glDisable(GL_BLEND);
    if (flip_v) quad((float)x, (float)y, (float)w, (float)h, 0, 1, 1, 0);
    else quad((float)x, (float)y, (float)w, (float)h, 0, 0, 1, 1);
    glEnable(GL_BLEND);
}

/* upload a CPU-rendered frame */
unsigned glp_upload(const u32 *argb, int w, int h)
{
    if (!cpu_tex || w != cpu_w || h != cpu_h) {
        if (cpu_tex) glDeleteTextures(1, &cpu_tex);
        glGenTextures(1, &cpu_tex); glBindTexture(GL_TEXTURE_2D, cpu_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
        cpu_w = w; cpu_h = h;
    }
    glBindTexture(GL_TEXTURE_2D, cpu_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, argb);
    return cpu_tex;
}
