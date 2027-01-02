/* HDR: bright things get brighter than white.
 *
 * OpenGL alone has no dependable way to show HDR on Windows.  So it draws the picture into a texture that it shares with Direct3D 11
 * (WGL_NV_DX_interop2), Direct3D turns it into HDR10 (BT.2020, PQ, 10 bits), and DXGI shows it.  That needs a window in which
 * OpenGL has never drawn: a child window, as large as the game's own.  It lets the mouse through and never has the focus, so the
 * light guns, mouse, keys, Alt+Enter and all the rest go on with the game's window.  OpenGL stays there too, unseen.
 *
 * Why HDR10 and not 16-bit floating point, which DXGI can show as well: Windows put those pictures through its compositor on one
 * of four screens, and then G-Sync does not work.
 *
 * The shared texture has 16-bit floating point numbers: (nits / paper white) ^ (1 / 2.2), in the colours of sRGB.  So 0 to 1 is what
 * it is in SDR, menu and text can be drawn and blended as ever, and only the game's picture has more than 1.  With P3 colours
 * there are numbers below 0.  It always begins with the bottom line, as OpenGL likes it.
 *
 * The libraries of Windows are loaded when HDR is wanted for the first time.  If something does not work, or stops working, there is a
 * reason in hdr_problem() and the game goes on without HDR.  hdr_update looks again twice a second.
 */
#include "lw.h"
#include "gl_api.h"
#include "hdr.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char problem[160];
static int state;
int hdr_state(void) { return state; }
const char *hdr_problem(void) { return problem; }

#ifdef _WIN32
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <dxgi1_6.h>
#include <d3d11.h>
#include <d3dcompiler.h>

static void *(*getproc)(const char *name);

#define RELEASE(type, p) do { if (p) { type##_Release(p); p = NULL; } } while (0)

static bool fail(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vsnprintf(problem, sizeof problem, fmt, ap); va_end(ap);
    return false;
}
/* what: at most 42 characters, then it all fits into the line of the menu, beside the arrow */
static bool failed(const char *what, HRESULT hr) { return fail("HDR error %08lx: %s", (unsigned long)hr, what); }

/* ---- Windows' libraries ---- */
static HRESULT (WINAPI *create_factory)(REFIID, void **);
static PFN_D3D11_CREATE_DEVICE create_device;
static pD3DCompile compile;

static void *from_windows(const char *dll, const char *name)
{
    HMODULE m = LoadLibraryExA(dll, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return m ? (void *)GetProcAddress(m, name) : NULL;
}
static bool open_libraries(void)
{
    if (compile) return true;
    create_factory = (HRESULT (WINAPI *)(REFIID, void **))from_windows("dxgi.dll", "CreateDXGIFactory1");
    create_device = (PFN_D3D11_CREATE_DEVICE)from_windows("d3d11.dll", "D3D11CreateDevice");
    if (create_factory && create_device) compile = (pD3DCompile)from_windows("d3dcompiler_47.dll", "D3DCompile");
    return compile || fail("HDR needs Windows 10 or 11");
}

/* ---- the mark ---- */
/* An error in the graphics driver can end the game while HDR starts, and then it would do so at every start.  So this file is there until some
   pictures have been shown, and it comes back if the driver was restarted too often.  If it is there at the next start, HDR waits until it is set
   to Off and on again, and the file stays as long.  If the driver restarts before HDR has shown its pictures, it stays too: the player may end
   the game before HDR is back */
static wchar_t mark[1100]; static bool marked, kept; static bool proven; static const char *waits;       /* kept: because of a restart of the driver.  proven: in this OpenGL the pictures have been shown.  waits: why HDR waits, or NULL */

static void set_mark(bool on)
{
    if (on == marked || !mark[0]) return;
    if (!on) { if (DeleteFileW(mark) || GetLastError() == ERROR_FILE_NOT_FOUND) marked = false; return; }      /* if another program has it open, it is tried again */
    HANDLE f = CreateFileW(mark, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    static const char why[] = "HDR is starting, or the graphics driver was restarted too often.\r\nIf this file is there when the game starts, HDR waits until it is set to Off and on again.\r\n"; DWORD n;
    WriteFile(f, why, sizeof why - 1, &n, NULL); FlushFileBuffers(f); CloseHandle(f); marked = true;       /* not only in Windows' memory */
}

/* ---- the graphics card ---- */
/* Direct3D must be on the same one as OpenGL: with another one NVIDIA's driver may crash as soon as the two are brought together.  The screen can
   be connected to another one, as in many laptops; then Windows copies the pictures */
static IDXGIAdapter1 *opengl_card(void)
{
    IDXGIFactory1 *f; IDXGIAdapter1 *a, *found = NULL; int fits = 0;
    if (FAILED(create_factory(&IID_IDXGIFactory1, (void **)&f))) return NULL;
    void (LWGL_APIENTRY *get_bytes)(GLenum, GLubyte *) = (void (LWGL_APIENTRY *)(GLenum, GLubyte *))getproc("glGetUnsignedBytevEXT");
    LUID id = { 0, 0 }; const char *by = (const char *)glGetString(GL_VENDOR);
    if (get_bytes) { get_bytes(0x9599 /* GL_DEVICE_LUID_EXT */, (GLubyte *)&id); for (int i = 0; i < 9 && glGetError() != GL_NO_ERROR; i++) {} }
    UINT vendor = !by ? 0 : strstr(by, "NVIDIA") ? 0x10de : strstr(by, "ATI") || strstr(by, "AMD") ? 0x1002 : strstr(by, "Intel") ? 0x8086 : 0;
    for (UINT i = 0; IDXGIFactory1_EnumAdapters1(f, i, &a) == S_OK; i++) {
        DXGI_ADAPTER_DESC1 d; IDXGIAdapter1_GetDesc1(a, &d);
        bool this_one = id.LowPart || id.HighPart ? !memcmp(&d.AdapterLuid, &id, sizeof id) : vendor && d.VendorId == vendor;
        if (this_one && !fits++) found = a; else IDXGIAdapter1_Release(a);
    }
    IDXGIFactory1_Release(f);
    if (fits > 1) { IDXGIAdapter1_Release(found); found = NULL; }       /* two of the same maker, and OpenGL does not say which */
    return found;
}

/* ---- the screen ---- */
/* TAKEN: HDR is on in Windows, but the screen shows SDR, because OpenGL draws straight into a window that fills it and is in front.  Then NVIDIA's
   driver takes the screen for itself (take_back).  OFF_OR_TAKEN: the same, or off; before Windows 11 24H2 nobody can tell */
static enum { NOT_SEEN, HAS_HDR, HAS_IT_OFF, HAS_NONE, OFF_OR_NONE, TAKEN, OFF_OR_TAKEN } screen;
static HWND game_window;
static float screen_peak;
int hdr_screen_peak(void) { return (int)(screen_peak + 0.5f); }

static bool fills_screen(void)
{
    RECT r; MONITORINFO m = { .cbSize = sizeof m };
    return GetClientRect(game_window, &r) && GetMonitorInfoW(MonitorFromWindow(game_window, MONITOR_DEFAULTTONEAREST), &m)
        && r.right >= m.rcMonitor.right - m.rcMonitor.left && r.bottom >= m.rcMonitor.bottom - m.rcMonitor.top;
}

/* The driver keeps the screen as long as the window is in front, even if OpenGL draws nothing any more.  It lets go when OpenGL shows a picture while the
   window does not fill the screen.  Then Windows puts the screen back into HDR at once */
static void take_back(void)
{
    RECT r; GetWindowRect(game_window, &r); int w = r.right - r.left, h = r.bottom - r.top; const UINT only_size = SWP_NOMOVE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE;
    HDC dc = GetDC(game_window);            /* the same as OpenGL's: the window has one of its own */
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    SetWindowPos(game_window, NULL, 0, 0, w, h - 1, only_size); SwapBuffers(dc); SetWindowPos(game_window, NULL, 0, 0, w, h, only_size);
    ReleaseDC(game_window, dc);
}

/* It shows SDR.  Does it have HDR at all, and is that off?  Only Windows' display settings know */
static int could_have_hdr(const wchar_t *device)
{
    DISPLAYCONFIG_PATH_INFO path[64]; DISPLAYCONFIG_MODE_INFO mode[128]; UINT32 paths = 64, modes = 128;
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path, &modes, mode, NULL) != ERROR_SUCCESS) return OFF_OR_NONE;
    for (UINT32 i = 0; i < paths; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name = { .header = { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof name, path[i].sourceInfo.adapterId, path[i].sourceInfo.id } };
        if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS || wcscmp(name.viewGdiDeviceName, device)) continue;
        /* the new one is there since Windows 11 24H2.  The old one says yes for every screen whose colours Windows manages */
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 now = { .header = { DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO_2, sizeof now, path[i].targetInfo.adapterId, path[i].targetInfo.id } };
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO old = { .header = { DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof old, path[i].targetInfo.adapterId, path[i].targetInfo.id } };
        if (DisplayConfigGetDeviceInfo(&now.header) == ERROR_SUCCESS) { if (now.highDynamicRangeSupported) return now.highDynamicRangeUserEnabled ? TAKEN : HAS_IT_OFF; }
        else if (DisplayConfigGetDeviceInfo(&old.header) != ERROR_SUCCESS) return OFF_OR_NONE;
        else if (old.advancedColorSupported) return old.wideColorEnforced ? OFF_OR_NONE : fills_screen() ? OFF_OR_TAKEN : HAS_IT_OFF;
    }
    return HAS_NONE;
}

/* Looks at the screen anew: a factory only knows what was there when it was made.  This takes a quarter of a millisecond */
static bool look_at_screen(HMONITOR monitor)
{
    IDXGIFactory1 *f; HRESULT hr = create_factory(&IID_IDXGIFactory1, (void **)&f);
    if (FAILED(hr)) return failed("DXGI does not start", hr);
    bool found = false; IDXGIAdapter1 *a; IDXGIOutput *o;
    for (UINT i = 0; !found && IDXGIFactory1_EnumAdapters1(f, i, &a) == S_OK; i++) {
        for (UINT k = 0; !found && IDXGIAdapter1_EnumOutputs(a, k, &o) == S_OK; k++) {
            DXGI_OUTPUT_DESC1 d; IDXGIOutput6 *o6 = NULL;
            if (SUCCEEDED(IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput6, (void **)&o6)) && SUCCEEDED(IDXGIOutput6_GetDesc1(o6, &d)) && d.Monitor == monitor) {
                found = true;
                screen = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 ? HAS_HDR : could_have_hdr(d.DeviceName);
                if (screen == HAS_HDR) screen_peak = d.MaxLuminance;
                else if (screen != TAKEN) screen_peak = 0;                  /* without HDR it says what the normal picture has */
            }
            RELEASE(IDXGIOutput6, o6); IDXGIOutput_Release(o);
        }
        IDXGIAdapter1_Release(a);
    }
    IDXGIFactory1_Release(f);
    return found || fail("HDR does not work: Windows does not know this screen");
}

/* ---- what both share ---- */
static HANDLE (WINAPI *share_open)(void *device);
static BOOL (WINAPI *share_close)(HANDLE share);
static HANDLE (WINAPI *share_add)(HANDLE share, void *object, GLuint name, GLenum type, GLenum access);
static BOOL (WINAPI *share_remove)(HANDLE share, HANDLE object);
static BOOL (WINAPI *share_lock)(HANDLE share, GLint n, HANDLE *objects);
static BOOL (WINAPI *share_unlock)(HANDLE share, GLint n, HANDLE *objects);

static HWND cover;                      /* the child window */
static bool running, covering, broken, asleep;  /* covering: it can be seen.  broken: to be ended in the next turn.  asleep: because the screen takes no pictures */
static ID3D11Device *device; static ID3D11DeviceContext *context;
static IDXGISwapChain3 *chain; static HANDLE chain_free; static bool room, tearing; static ULONGLONG shown;       /* room: the screen has taken the last picture; shown: when that was handed over */
static ID3D11RenderTargetView *back;
static ID3D11VertexShader *d3d_vs; static ID3D11PixelShader *d3d_ps; static ID3D11Buffer *d3d_numbers;
static ID3D11Texture2D *shared; static ID3D11ShaderResourceView *shared_view;
static HANDLE share, share_tex; static bool locked;     /* locked: OpenGL may use it, Direct3D may not */
static GLuint gl_tex, gl_fbo; static int width, height, shared_w, shared_h, pictures;

#define CHAIN_FLAGS (DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0))

static const char *d3d_src =
"Texture2D<float4> picture : register(t0);\n"
"cbuffer numbers : register(b0) { float white, peak; int lines, unused; };\n"
"float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3.0 : -1.0, i == 2 ? -3.0 : 1.0, 0.0, 1.0); }\n"
"static const float3x3 to2020 = { 0.6274039, 0.3292830, 0.0433131, 0.0690973, 0.9195404, 0.0113623, 0.0163914, 0.0880133, 0.8955953 };\n"
"float3 pq(float3 nits) { float3 y = pow(saturate(nits / 10000.0), 0.1593017578125); return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375); }\n"
"float4 ps(float4 pos : SV_Position) : SV_Target {\n"
"  int2 at = int2(pos.xy); float3 c = picture.Load(int3(at.x, lines - 1 - at.y, 0)).rgb;\n"
"  if (!any(c)) return float4(0.0, 0.0, 0.0, 1.0);\n"
"  float noise = frac(52.9829189 * frac(dot(float2(at), float2(0.06711056, 0.00583715)))) - 0.5;\n"     /* hides the steps of 10 bits */
"  return float4(min(pq(mul(to2020, sign(c) * pow(abs(c), 2.2)) * white) + noise / 1023.0, pq(peak)), 1.0);\n"
"}\n";

static ID3DBlob *compiled(const char *entry, const char *target)
{
    ID3DBlob *code = NULL, *errors = NULL;
    HRESULT hr = compile(d3d_src, strlen(d3d_src), NULL, NULL, NULL, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    if (errors) ID3D10Blob_Release(errors);
    return FAILED(hr) ? failed("its Direct3D shader cannot be built", hr), NULL : code;
}

static bool make_shaders(void)
{
    ID3DBlob *v = compiled("vs", "vs_5_0"), *p = v ? compiled("ps", "ps_5_0") : NULL; HRESULT hr = E_FAIL;
    if (p) {
        D3D11_BUFFER_DESC d = { .ByteWidth = 16, .Usage = D3D11_USAGE_DEFAULT, .BindFlags = D3D11_BIND_CONSTANT_BUFFER };
        hr = ID3D11Device_CreateVertexShader(device, ID3D10Blob_GetBufferPointer(v), ID3D10Blob_GetBufferSize(v), NULL, &d3d_vs);
        if (SUCCEEDED(hr)) hr = ID3D11Device_CreatePixelShader(device, ID3D10Blob_GetBufferPointer(p), ID3D10Blob_GetBufferSize(p), NULL, &d3d_ps);
        if (SUCCEEDED(hr)) hr = ID3D11Device_CreateBuffer(device, &d, NULL, &d3d_numbers);
        if (FAILED(hr)) failed("its Direct3D shader cannot be loaded", hr);
        ID3D10Blob_Release(p);
    }
    if (v) ID3D10Blob_Release(v);
    return SUCCEEDED(hr);
}

static void free_shared(void)
{
    if (locked) { share_unlock(share, 1, &share_tex); locked = false; }
    if (share_tex) { share_remove(share, share_tex); share_tex = NULL; }
    if (gl_tex) { glDeleteTextures(1, &gl_tex); gl_tex = 0; }
    RELEASE(ID3D11ShaderResourceView, shared_view); RELEASE(ID3D11Texture2D, shared);
}

/* The texture that both use.  The swap chain's own pictures are never shared with OpenGL: that is known to crash NVIDIA's driver after
   a change of the size */
static bool make_shared(int w, int h)
{
    HRESULT hr; D3D11_TEXTURE2D_DESC d = { .Width = (UINT)w, .Height = (UINT)h, .MipLevels = 1, .ArraySize = 1, .Format = DXGI_FORMAT_R16G16B16A16_FLOAT, .SampleDesc = { 1, 0 },
                               .Usage = D3D11_USAGE_DEFAULT, .BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE };
    hr = ID3D11Device_CreateTexture2D(device, &d, NULL, &shared);
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(device, (ID3D11Resource *)shared, NULL, &shared_view);
    if (FAILED(hr)) return failed("no memory for the picture", hr);
    glGenTextures(1, &gl_tex);
    share_tex = share_add(share, shared, gl_tex, GL_TEXTURE_2D, 2 /* WGL_ACCESS_WRITE_DISCARD_NV */);
    if (!share_tex || !share_lock(share, 1, &share_tex)) return failed("OpenGL and Direct3D share no picture", GetLastError());
    locked = true;
    if (!gl_fbo) glGenFramebuffers(1, &gl_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, gl_fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gl_tex, 0);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER); glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) return failed("OpenGL cannot draw into the shared picture", status);
    shared_w = w; shared_h = h;
    return true;
}

/* the swap chain is w x h now: a view of it, and the shared texture if it is too small.  It is made as large as the screen at once, and a smaller
   picture uses a part of it, because sharing another one is what drivers have the most trouble with */
static bool make_pictures(HWND window, int w, int h)
{
    ID3D11Texture2D *b; HRESULT hr = IDXGISwapChain3_GetBuffer(chain, 0, &IID_ID3D11Texture2D, (void **)&b);
    if (SUCCEEDED(hr)) { hr = ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)b, NULL, &back); ID3D11Texture2D_Release(b); }
    if (SUCCEEDED(hr)) hr = IDXGISwapChain3_SetColorSpace1(chain, DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020);
    if (FAILED(hr)) return failed("the screen does not take HDR10", hr);
    width = w; height = h;
    if (shared && w <= shared_w && h <= shared_h) return true;
    MONITORINFO m = { .cbSize = sizeof m }; int sw = w, sh = h;
    if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &m)) {
        if (sw < m.rcMonitor.right - m.rcMonitor.left) sw = m.rcMonitor.right - m.rcMonitor.left;
        if (sh < m.rcMonitor.bottom - m.rcMonitor.top) sh = m.rcMonitor.bottom - m.rcMonitor.top;
    }
    free_shared();
    return make_shared(sw, sh);
}

static LRESULT CALLBACK cover_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(w, NULL); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static bool card_gone; static ULONGLONG ended;          /* ended: when HDR was on, or tried to be, the last time */
static unsigned errors, naps, restarts;         /* in a row: until HDR has run for ten seconds */
bool hdr_card_gone(void) { bool gone = card_gone; card_gone = false; return gone; }

static void stop(void)
{
    bool was = device != NULL;
    /* nothing of OpenGL's may be touched any more when it is gone, not even to delete it: the driver may crash */
    if (lwgl_lost() || (device && FAILED(ID3D11Device_GetDeviceRemovedReason(device)))) { card_gone = true; locked = false; share = share_tex = NULL; gl_tex = gl_fbo = 0; }
    free_shared();
    if (gl_fbo) { glDeleteFramebuffers(1, &gl_fbo); gl_fbo = 0; }
    if (share) { share_close(share); share = NULL; }
    if (context) ID3D11DeviceContext_ClearState(context);
    RELEASE(ID3D11RenderTargetView, back); RELEASE(ID3D11Buffer, d3d_numbers); RELEASE(ID3D11PixelShader, d3d_ps); RELEASE(ID3D11VertexShader, d3d_vs);
    if (chain_free) { CloseHandle(chain_free); chain_free = NULL; }
    RELEASE(IDXGISwapChain3, chain);
    if (context) ID3D11DeviceContext_Flush(context);
    RELEASE(ID3D11DeviceContext, context); RELEASE(ID3D11Device, device);
    if (cover) { DestroyWindow(cover); cover = NULL; }
    running = covering = broken = false;
    if (was) ended = GetTickCount64();                          /* and not before: it may have taken long */
    if (!waits && !kept && !card_gone) set_mark(false);         /* card_gone: hdr_lost decides */
}

static bool make_look(void);
static bool start(HWND window, IDXGIAdapter1 *card)
{
    HRESULT hr; RECT r; GetClientRect(window, &r);
    if (!card) return fail("HDR does not work: OpenGL's graphics card has no Direct3D");
    share_open = (HANDLE (WINAPI *)(void *))getproc("wglDXOpenDeviceNV"); share_close = (BOOL (WINAPI *)(HANDLE))getproc("wglDXCloseDeviceNV");
    share_add = (HANDLE (WINAPI *)(HANDLE, void *, GLuint, GLenum, GLenum))getproc("wglDXRegisterObjectNV");
    share_remove = (BOOL (WINAPI *)(HANDLE, HANDLE))getproc("wglDXUnregisterObjectNV");
    share_lock = (BOOL (WINAPI *)(HANDLE, GLint, HANDLE *))getproc("wglDXLockObjectsNV"); share_unlock = (BOOL (WINAPI *)(HANDLE, GLint, HANDLE *))getproc("wglDXUnlockObjectsNV");
    if (!share_open || !share_close || !share_add || !share_remove || !share_lock || !share_unlock) return fail("HDR does not work with this graphics driver");

    if (!proven || !asleep) set_mark(true);         /* but not every time it looks whether the screen is on again */
    pictures = 0;
    if (FAILED(hr = create_device((IDXGIAdapter *)card, D3D_DRIVER_TYPE_UNKNOWN, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &device, NULL, &context))) return failed("Direct3D does not start", hr);
    if (!(share = share_open(device))) return failed("OpenGL and Direct3D do not work together", GetLastError());
    if (!make_shaders() || !make_look()) return false;

    static ATOM class; WNDCLASSW c = { .lpfnWndProc = cover_proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"LuckyWildHDR" };
    if (!class) class = RegisterClassW(&c);
    /* disabled: mouse and keys are for the window below.  It is shown with the first picture */
    cover = CreateWindowExW(WS_EX_NOPARENTNOTIFY, L"LuckyWildHDR", L"", WS_CHILD | WS_DISABLED, 0, 0, r.right, r.bottom, window, NULL, c.hInstance, NULL);
    if (!cover) return failed("no window for the picture", GetLastError());

    IDXGIFactory2 *f; IDXGIFactory5 *f5; BOOL yes = FALSE; IDXGISwapChain1 *first = NULL;
    if (FAILED(hr = IDXGIAdapter1_GetParent(card, &IID_IDXGIFactory2, (void **)&f))) return failed("DXGI is too old", hr);
    if (SUCCEEDED(IDXGIFactory2_QueryInterface(f, &IID_IDXGIFactory5, (void **)&f5))) { IDXGIFactory5_CheckFeatureSupport(f5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &yes, sizeof yes); IDXGIFactory5_Release(f5); }
    tearing = yes;
    DXGI_SWAP_CHAIN_DESC1 d = { .Width = (UINT)r.right, .Height = (UINT)r.bottom, .Format = DXGI_FORMAT_R10G10B10A2_UNORM, .SampleDesc = { 1, 0 }, .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
                                .BufferCount = 3, .Scaling = DXGI_SCALING_NONE, .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD, .AlphaMode = DXGI_ALPHA_MODE_IGNORE, .Flags = CHAIN_FLAGS };
    hr = IDXGIFactory2_CreateSwapChainForHwnd(f, (IUnknown *)device, cover, &d, NULL, NULL, &first);
    if (SUCCEEDED(hr)) { hr = IDXGISwapChain1_QueryInterface(first, &IID_IDXGISwapChain3, (void **)&chain); IDXGISwapChain1_Release(first); }
    IDXGIFactory2_MakeWindowAssociation(f, cover, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
    IDXGIFactory2_Release(f);
    if (FAILED(hr)) return failed("DXGI cannot show a picture", hr);
    IDXGISwapChain3_SetMaximumFrameLatency(chain, 1); chain_free = IDXGISwapChain3_GetFrameLatencyWaitableObject(chain);      /* no picture waits behind another one */
    room = false; shown = GetTickCount64();
    return make_pictures(window, r.right, r.bottom);
}

static void look_init(void);
static bool afresh;        /* look at everything anew, and forget the errors */
void hdr_init(const char *base_dir, void *(*gp)(const char *name))
{
    getproc = gp; proven = false; afresh = true; look_init();
    if (mark[0]) return;
    char path[1100]; snprintf(path, sizeof path, "%shdr_starts.txt", base_dir);
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, mark, 1100)) { mark[0] = 0; return; }
    marked = GetFileAttributesW(mark) != INVALID_FILE_ATTRIBUTES;
    if (marked) waits = "HDR did not go well last time.  Off and on again tries it";
}

static ULONGLONG since;                         /* when HDR began the last time, or tried to */

/* When to try again after something went wrong.  Every try stops the game for about a tenth of a second, so they become rarer: the first after half a
   second, in the end one every five minutes.  Something new leads to a try at once: another screen, HDR switched on in Windows, the window in front
   again, the option chosen again, or a new OpenGL.  While the screen is off (a nap) nobody sees the tries, and nobody tells when it is on again */
static ULONGLONG next_try(ULONGLONG now)
{
    return now + (asleep ? (naps < 6 ? 500u << naps++ : 30000) : errors < 10 ? 500u << errors++ : 300000);
}

bool hdr_update(void *window, bool want)
{
    static ULONGLONG look_again, try_again; static HMONITOR on; static bool was_front;
    ULONGLONG now = GetTickCount64(); game_window = window;
    if (!want) {
        waits = NULL; kept = false; set_mark(false);
        running = false; afresh = true; state = HDR_FINE; problem[0] = 0; return false;
    }
    if (waits) { state = HDR_ERROR; return fail("%s", waits); }
    if (afresh) { afresh = asleep = false; look_again = try_again = 0; errors = 0; }
    if (broken) {       /* its last picture stays until OpenGL has one: hdr_swapped */
        broken = running = false; state = HDR_ERROR;
        if (now - since > 10000) errors = naps = restarts = 0;
        if (asleep) errors = 0;         /* it had worked */
        look_again = now + 500; try_again = next_try(now);
    }
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    if (monitor == on && now < look_again) return running;
    bool front = GetForegroundWindow() == (HWND)window, back_again = front && !was_front;
    if (monitor != on) screen_peak = 0;
    if (monitor != on || (back_again && !running)) { on = monitor; try_again = 0; errors = 0; }
    was_front = front; look_again = now + 500; state = HDR_ERROR;
    if (!getproc) return fail("HDR needs OpenGL 3.3");
    if (!open_libraries()) return false;

    int was = screen == TAKEN ? HAS_HDR : screen;
    if (!look_at_screen(monitor)) { screen = NOT_SEEN; screen_peak = 0; }
    if ((screen == TAKEN ? HAS_HDR : (int)screen) != was) { try_again = 0; errors = 0; }
    if (running && screen == TAKEN && now - since > 5000) {     /* it should have been back in HDR for long.  Trying it often would not help */
        running = false; errors = 10; try_again = next_try(now); fail("HDR is on in Windows, but this screen stays in SDR");
    } else if (screen != HAS_HDR && screen != TAKEN) {
        running = false;
        if (screen == HAS_IT_OFF) { state = HDR_WINDOWS_OFF; fail("HDR is off in Windows.  Windows + Alt + B turns it on"); }
        if (screen == OFF_OR_NONE) { state = HDR_WINDOWS_OFF; fail("HDR is off in Windows (Windows + Alt + B), or there is none"); }
        if (screen == OFF_OR_TAKEN) fail("Windows shows no HDR in full screen.  Try it in a window");
        if (screen == HAS_NONE) { state = HDR_NO_SCREEN; fail("This screen has no HDR"); }
    } else if (running) { state = HDR_FINE; if (now - since > 10000) errors = naps = restarts = 0; }
    else if (now >= try_again && !IsIconic(window)) {
        stop();
        if (card_gone) return false;        /* and OpenGL with it */
        if (screen == TAKEN && fills_screen()) take_back();
        IDXGIAdapter1 *card = opengl_card(); since = now;
        if (start(window, card)) { running = true; state = HDR_FINE; problem[0] = 0; }
        else { stop(); asleep = false; try_again = next_try(now); ended = GetTickCount64(); }
        RELEASE(IDXGIAdapter1, card);
    }
    return running;
}

/* ---- the picture ---- */
static void broke(void) { broken = true; if (FAILED(ID3D11Device_GetDeviceRemovedReason(device))) card_gone = true; }

unsigned hdr_begin(int w, int h)
{
    if (!running || broken) return 0;
    if (w < 1 || h < 1) { w = width; h = height; }      /* minimised */
    if (w != width || h != height) {
        ID3D11DeviceContext_ClearState(context); RELEASE(ID3D11RenderTargetView, back);
        SetWindowPos(cover, NULL, 0, 0, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOOWNERZORDER);
        HRESULT hr = IDXGISwapChain3_ResizeBuffers(chain, 0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, CHAIN_FLAGS);
        if (FAILED(hr) ? !failed("the picture's size cannot be changed", hr) : !make_pictures(game_window, w, h)) { broke(); return 0; }
    }
    if (!locked) { broke(); return 0; }
    return gl_fbo;
}

/* until the screen has taken the last picture */
static bool wait_for_room(DWORD ms) { return room = room || WaitForSingleObjectEx(chain_free, ms, FALSE) == WAIT_OBJECT_0; }

bool hdr_show(const hdr_settings *s, bool vsync)
{
    if (!running || broken || !locked) return false;
    if (!wait_for_room(16)) {
        /* The screen is off, or the graphics card is gone.  Another picture would only wait behind the last one, and up to 64 of them would
           come first when the screen is back.  So this one is left out, and the game goes on at about its own speed.  If it takes long,
           OpenGL has a try, but not before Windows would have restarted a graphics card that hangs: that takes two seconds */
        HRESULT gone = ID3D11Device_GetDeviceRemovedReason(device);
        if (FAILED(gone)) { failed("the graphics driver was restarted", gone); broken = card_gone = true; }
        else if (GetTickCount64() - shown > 3000) broken = asleep = !fail("HDR does not work: the screen takes no picture");
        return false;
    }
    if (lwgl_lost()) { broken = card_gone = true; return false; }          /* then nothing may touch the picture any more */
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glFlush();
    locked = !share_unlock(share, 1, &share_tex);
    if (locked) { failed("OpenGL does not hand over the picture", GetLastError()); broke(); return false; }
    struct { float white, peak; int lines, unused; } n = { (float)(s->paper < s->peak ? s->paper : s->peak), (float)s->peak, height, 0 };
    D3D11_VIEWPORT v = { 0, 0, (float)width, (float)height, 0, 1 }; ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_UpdateSubresource(context, (ID3D11Resource *)d3d_numbers, 0, NULL, &n, 0, 0);
    ID3D11DeviceContext_OMSetRenderTargets(context, 1, &back, NULL); ID3D11DeviceContext_RSSetViewports(context, 1, &v);
    ID3D11DeviceContext_IASetPrimitiveTopology(context, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(context, d3d_vs, NULL, 0); ID3D11DeviceContext_PSSetShader(context, d3d_ps, NULL, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(context, 0, 1, &d3d_numbers); ID3D11DeviceContext_PSSetShaderResources(context, 0, 1, &shared_view);
    ID3D11DeviceContext_Draw(context, 3, 0);
    ID3D11DeviceContext_PSSetShaderResources(context, 0, 1, &none);
    HRESULT hr = IDXGISwapChain3_Present(chain, vsync ? 1 : 0, !vsync && tearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
    if (FAILED(hr)) { failed("the picture cannot be shown", hr); broke(); return false; }
    bool first = !covering; room = asleep = false; shown = GetTickCount64();
    if (first) { ShowWindow(cover, SW_SHOWNA); covering = true; }
    if (++pictures == 30) { proven = true; kept = false; set_mark(false); }
    /* now, and not before the next picture: so the game looks at mouse and keys for it as late as it can */
    wait_for_room(100);
    /* this takes a quarter of a millisecond, and now there is time for it */
    locked = share_lock(share, 1, &share_tex) != 0;
    if (!locked) { failed("OpenGL does not get the picture back", GetLastError()); broke(); }
    return first;
}

void hdr_swapped(void) { if (cover && !running) stop(); }
void hdr_close(void) { stop(); }
bool hdr_lost(bool too_often)
{
    /* a graphics card that hangs is only noticed after two seconds.  But if HDR has been off for longer, it was something else */
    ULONGLONG now = GetTickCount64(); bool there = since && (cover || now - ended < 3000), soon = there && now - since < 10000;
    if (there) restarts = soon ? restarts + 1 : 0;
    if (soon && marked) kept = true;            /* it had not shown its pictures yet */
    since = 0; state = HDR_ERROR;
    if (restarts > 1 || too_often) {
        waits = restarts > 1 && !too_often ? "HDR restarts the graphics driver.  Off and on again tries it" : "Too many restarts of the driver.  Off and on again tries HDR";
        restarts = 0; set_mark(true);
    }
    fail("%s", waits ? waits : "The graphics driver was restarted.  HDR comes back by itself");
    locked = false; share = share_tex = NULL; gl_tex = gl_fbo = 0; stop(); card_gone = false;
    if (!waits && !kept) set_mark(false);
    return soon;
}

/* ---- the look ---- */
static const char *vs_src =
"#version 330 core\n"
"uniform vec4 uRect, uView;\n"
"out vec2 vUV;\n"
"const vec2 c[4] = vec2[4](vec2(0.0,0.0), vec2(1.0,0.0), vec2(0.0,1.0), vec2(1.0,1.0));\n"
"void main() {\n"
"  vec2 p = uRect.xy + c[gl_VertexID] * uRect.zw; vUV = c[gl_VertexID];\n"
"  gl_Position = vec4(p.x / uView.x * 2.0 - 1.0, 1.0 - p.y / uView.y * 2.0, 0.0, 1.0);\n"
"}\n";

/* How much of the game's own picture is pure white (Y above 0.95).  The game makes the whole screen white for one picture at every hit
   ("DAMAGE!"), and the windscreen for four when it breaks, at the start of a stage.  These flashes must not become brighter than white.
   Their share of pure white is at least 0.85 and 0.59, that of all other pictures at most 0.38, measured in all six stages.  The average
   brightness would not tell them apart: an explosion that fills the windscreen has 0.60 to 0.66, as much as the breaking windscreen, and it
   must stay bright.  Only the arcade's own columns count: at 16:9 the sides can be black.  First every line by itself, then all */
static const char *lines_src =
"#version 330 core\n"
"uniform sampler2D tex; uniform int first, cols, scale;\n"
"out vec4 frag;\n"
"void main() {\n"
"  float sum = 0.0; int y = int(gl_FragCoord.x) * scale + scale / 2;\n"
"  for (int x = 0; x < cols; x++) sum += float(dot(pow(texelFetch(tex, ivec2((first + x) * scale + scale / 2, y), 0).rgb, vec3(2.2)), vec3(0.2126, 0.7152, 0.0722)) > 0.95);\n"
"  frag = vec4(sum / float(cols));\n"
"}\n";
static const char *all_src =
"#version 330 core\n"
"uniform sampler2D tex; uniform int cols;\n"
"out vec4 frag;\n"
"void main() { float sum = 0.0; for (int x = 0; x < cols; x++) sum += texelFetch(tex, ivec2(x, 0), 0).r; frag = vec4(sum / float(cols)); }\n";

/* P, W: peak and paper white in nits.  c: the colour in linear light, Y: how bright it is, f: how much brighter it gets */
static const char *look_src =
"#version 330 core\n"
"in vec2 vUV; out vec4 frag;\n"
"uniform sampler2D tex, white; uniform vec4 uNits; uniform int strong, p3;\n"       /* uNits: P, W, gamma */
"void main() {\n"
"  float P = uNits.x, W = uNits.y, f; vec3 c = texture(tex, vUV).rgb;\n"
"  c = pow(mix(vec3(0.0), min(c, 1.0), greaterThan(c, vec3(0.0))), vec3(uNits.z));\n"       /* a shader may leave its range, and then there is also what is not a number */
"  float Y = dot(c, vec3(0.2126, 0.7152, 0.0722));\n"
"  if (strong != 0) {\n"
"    W = min(W, P / 1.5);\n"
"    float R = P / W, e = R / (R - 1.0), o = 1.0 - 0.5 * e / (e - 0.5);\n"
"    f = Y <= 0.5 ? 1.0 / (1.0 - Y) : (o + Y * e / (e - Y)) / Y;\n"
"  } else {\n"
"    float s = clamp((Y - 0.35) / 0.65, 0.0, 1.0);\n"
"    f = 1.0 + ((W + 0.35 * (P - W)) / W - 1.0) * s * s;\n"
"  }\n"
"  f = mix(f, 1.0, clamp((texelFetch(white, ivec2(0), 0).r - 0.45) / 0.10, 0.0, 1.0));\n"
"  vec3 n = c * f * W; float top = max(n.r, max(n.g, n.b));\n"
"  if (top > P) n *= P / top;\n"
"  if (p3 != 0) n = mat3(1.2249402, -0.0420570, -0.0196376, -0.2249402, 1.0420570, -0.0786360, 0.0, 0.0, 1.0982736) * n;\n"
"  n /= min(uNits.y, P);\n"        /* to 1 for the white of menu and text */
"  frag = vec4(sign(n) * pow(abs(n), vec3(1.0 / 2.2)), 1.0);\n"
"}\n";

#define GL_R32F 0x822E
static GLuint p_lines, p_all, p_look, vao, white_fbo, lines_tex, white_tex;
static void look_init(void) { p_look = 0; }         /* OpenGL is new: make them again */

static GLuint program(const char *fs)
{
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER), p = glCreateProgram(); GLint ok = 0;
    glShaderSource(v, 1, &vs_src, NULL); glCompileShader(v); glShaderSource(f, 1, &fs, NULL); glCompileShader(f);
    glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}

static void filter(GLuint tex, GLint how)
{
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, how); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, how);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static GLuint small_texture(int w)
{
    GLuint t; glGenTextures(1, &t); filter(t, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, 1, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
    return t;
}

/* draws program p into a part of a framebuffer of this size */
static void draw(GLuint p, GLuint fbo, int fw, int fh, int x, int y, int w, int h)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, fw, fh);
    glUniform4f(glGetUniformLocation(p, "uView"), (float)fw, (float)fh, 0, 0); glUniform4f(glGetUniformLocation(p, "uRect"), (float)x, (float)y, (float)w, (float)h);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* of cols columns in a texture, from first on.  One number for each of its lines, or for all */
static void share_of_white(GLuint p, GLuint from, GLuint to, int first, int cols, int scale, int n)
{
    glUseProgram(p); glBindTexture(GL_TEXTURE_2D, from);
    glUniform1i(glGetUniformLocation(p, "tex"), 0); glUniform1i(glGetUniformLocation(p, "first"), first); glUniform1i(glGetUniformLocation(p, "cols"), cols); glUniform1i(glGetUniformLocation(p, "scale"), scale);
    glBindFramebuffer(GL_FRAMEBUFFER, white_fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
    draw(p, white_fbo, n, 1, 0, 0, n, 1);
}

static bool make_look(void)
{
    if (p_look) return true;
    p_lines = program(lines_src); p_all = program(all_src); p_look = p_lines && p_all ? program(look_src) : 0;
    if (!p_look) return fail("HDR does not work: OpenGL cannot build its shaders");
    glActiveTexture(GL_TEXTURE0); glGenVertexArrays(1, &vao); glGenFramebuffers(1, &white_fbo); lines_tex = small_texture(LW_VIS_H); white_tex = small_texture(1);
    return true;
}

void hdr_game(const hdr_settings *s, unsigned tex, unsigned own, int first, int scale, int x, int y, int w, int h, bool smooth)
{
    glActiveTexture(GL_TEXTURE0); glDisable(GL_BLEND);
    glBindVertexArray(vao);
    filter(own, GL_NEAREST);
    share_of_white(p_lines, own, lines_tex, first, LW_VIS_W, scale, LW_VIS_H);
    share_of_white(p_all, lines_tex, white_tex, 0, LW_VIS_H, 1, 1);
    glActiveTexture(GL_TEXTURE0 + 1); glBindTexture(GL_TEXTURE_2D, white_tex); glActiveTexture(GL_TEXTURE0);
    filter(tex, smooth ? GL_LINEAR : GL_NEAREST);
    glUseProgram(p_look); glUniform1i(glGetUniformLocation(p_look, "tex"), 0); glUniform1i(glGetUniformLocation(p_look, "white"), 1);
    glUniform4f(glGetUniformLocation(p_look, "uNits"), (float)s->peak, (float)s->paper, (float)s->gamma, 0);
    glUniform1i(glGetUniformLocation(p_look, "strong"), s->look == HDR_STRONG); glUniform1i(glGetUniformLocation(p_look, "p3"), s->wide);
    draw(p_look, gl_fbo, width, height, x, y, w, h);
}

#else
int hdr_screen_peak(void) { return 0; }
void hdr_init(const char *base_dir, void *(*getproc)(const char *name)) { (void)base_dir; (void)getproc; }
bool hdr_update(void *window, bool want)
{
    (void)window; state = want ? HDR_ERROR : HDR_FINE; snprintf(problem, sizeof problem, "%s", want ? "HDR is only there on Windows" : "");
    return false;
}
unsigned hdr_begin(int w, int h) { (void)w; (void)h; return 0; }
void hdr_game(const hdr_settings *s, unsigned tex, unsigned own, int first, int scale, int x, int y, int w, int h, bool smooth)
{
    (void)s; (void)tex; (void)own; (void)first; (void)scale; (void)x; (void)y; (void)w; (void)h; (void)smooth;
}
bool hdr_show(const hdr_settings *s, bool vsync) { (void)s; (void)vsync; return false; }
void hdr_swapped(void) {}
void hdr_close(void) {}
bool hdr_card_gone(void) { return false; }
bool hdr_lost(bool too_often) { (void)too_often; return false; }
#endif
