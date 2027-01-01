#define LWGL_NO_MACROS
#include "gl_api.h"
#define LWGL_DEF(ret, name, args) PFN_##name lw_##name;
LWGL_FUNCS(LWGL_DEF)
#undef LWGL_DEF
static GLenum (LWGL_APIENTRY *reset_status)(void);
int lwgl_lost(void) { return reset_status && reset_status() != GL_NO_ERROR; }
int lwgl_load(void *(*getproc)(const char *name))
{
    int ok = 1;
#define LWGL_GET(ret, name, args) lw_##name = (PFN_##name)getproc(#name); if (!lw_##name) ok = 0;
    LWGL_FUNCS(LWGL_GET)
#undef LWGL_GET
    reset_status = (GLenum (LWGL_APIENTRY *)(void))getproc("glGetGraphicsResetStatusARB");
    if (!reset_status) reset_status = (GLenum (LWGL_APIENTRY *)(void))getproc("glGetGraphicsResetStatus");
    return ok;
}
