#define LWGL_NO_MACROS
#include "gl_api.h"
#define LWGL_DEF(ret, name, args) PFN_##name lw_##name;
LWGL_FUNCS(LWGL_DEF)
#undef LWGL_DEF
static GLenum (LWGL_APIENTRY *reset_status)(void); static int lost;
int lwgl_resetting(void) { if (!reset_status || reset_status() == GL_NO_ERROR) return 0; lost = 1; return 1; }
int lwgl_lost(void) { lwgl_resetting(); return lost; }       /* the driver may say it only once */
int lwgl_known_lost(void) { return lost; }                   /* without asking */
int lwgl_load(void *(*getproc)(const char *name), int tells)
{
    int ok = 1; lost = 0; reset_status = NULL;
#define LWGL_GET(ret, name, args) lw_##name = (PFN_##name)getproc(#name); if (!lw_##name) ok = 0;
    LWGL_FUNCS(LWGL_GET)
#undef LWGL_GET
    if (tells) reset_status = (GLenum (LWGL_APIENTRY *)(void))getproc("glGetGraphicsResetStatusARB");
    if (tells && !reset_status) reset_status = (GLenum (LWGL_APIENTRY *)(void))getproc("glGetGraphicsResetStatus");
    return ok;
}
