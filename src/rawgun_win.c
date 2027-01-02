/* Light guns and mice in Windows: Raw Input tells them apart.  Nothing is decided here, guns.c does that */
#ifdef _WIN32
#include <windows.h>
#include <hidsdi.h>
#include <stdio.h>
#include <string.h>
#include "guns.h"
#include "front.h"

static double speed = 1;        /* pixels for each step that a mouse reports */
static RAWINPUTDEVICELIST list[256]; static UINT listed;

static bool is_listed(const void *dev) { for (UINT i = 0; i < listed; i++) if (list[i].hDevice == dev) return true; return false; }

static void plugged(HANDLE dev)
{
    RID_DEVICE_INFO info = { .cbSize = sizeof info }; UINT n = sizeof info; wchar_t path[300] = L""; char file[300] = "";
    if (guns_known(dev)) return;
    if (dev) {      /* NULL: from a touchpad, or another program */
        if (GetRawInputDeviceInfoW(dev, RIDI_DEVICEINFO, &info, &n) == (UINT)-1 || info.dwType != RIM_TYPEMOUSE) return;
        n = 299;
        if (GetRawInputDeviceInfoW(dev, RIDI_DEVICENAME, path, &n) == (UINT)-1 || !WideCharToMultiByte(CP_UTF8, 0, path, -1, file, sizeof file, NULL, NULL)) file[0] = 0;
    }
    guns_plugged(dev, file);
}

/* what is plugged in now */
void rawgun_look(void)
{
    UINT n = 256; n = GetRawInputDeviceList(list, &n, sizeof list[0]);
    if (n == (UINT)-1) return;
    listed = n; guns_still_here(is_listed);
    for (UINT i = 0; i < n; i++) if (list[i].dwType == RIM_TYPEMOUSE) plugged(list[i].hDevice);
}

/* Without RIDEV_INPUTSINK nothing comes while another window is in front.  What is plugged in or out is reported as well */
void rawgun_init(void *hwnd)
{
    RAWINPUTDEVICE rid = { 0x01, 0x02, RIDEV_DEVNOTIFY, (HWND)hwnd };
    if (!RegisterRawInputDevices(&rid, 1, sizeof rid)) return;
    /* as fast as the Windows pointer, but without its acceleration */
    int set = 10; SystemParametersInfoW(SPI_GETMOUSESPEED, 0, &set, 0);
    speed = set < 1 ? 1 : set <= 2 ? set / 32.0 : set <= 10 ? (set - 2) / 8.0 : 1 + (set - 10) / 4.0;
    guns_left_handed(GetSystemMetrics(SM_SWAPBUTTON) != 0);
    rawgun_look();
}

/* "Logitech USB Receiver": what those in the list say about themselves.  Only for the Gun test, because it can take a while */
void rawgun_names(void)
{
    const char *file;
    for (const void *dev; dev = guns_nameless(&file), file; ) {
        wchar_t path[300], maker[256] = L"", product[256] = L"", both[520]; char name[800] = "";
        MultiByteToWideChar(CP_UTF8, 0, file, -1, path, 300);
        HANDLE f = file[0] ? CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL) : INVALID_HANDLE_VALUE;      /* Windows keeps it for itself, so neither to read nor to write */
        if (f != INVALID_HANDLE_VALUE) {
            if (!HidD_GetManufacturerString(f, maker, sizeof maker)) maker[0] = 0;
            if (!HidD_GetProductString(f, product, sizeof product)) product[0] = 0;
            CloseHandle(f);
        }
        maker[255] = product[255] = 0;
        bool twice = !_wcsnicmp(product, maker, wcslen(maker));
        _snwprintf(both, 520, L"%ls%ls%ls", twice ? L"" : maker, twice || !product[0] ? L"" : L" ", product); both[519] = 0;
        if (!WideCharToMultiByte(CP_UTF8, 0, both, -1, name, sizeof name, NULL, NULL)) name[0] = 0;
        guns_named(dev, file[0] ? name : "Touchpad or another program");
    }
}

void rawgun_message(unsigned msg, unsigned long long wp, long long lp)
{
    if (msg == WM_INPUT_DEVICE_CHANGE) { if (wp == GIDC_ARRIVAL) plugged((HANDLE)(intptr_t)lp); else guns_unplugged((HANDLE)(intptr_t)lp); }
    if (msg != WM_INPUT) return;
    RAWINPUT ri; UINT size = sizeof ri;
    if (GetRawInputData((HRAWINPUT)(intptr_t)lp, RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1 || ri.header.dwType != RIM_TYPEMOUSE) return;
    HANDLE dev = ri.header.hDevice; const RAWMOUSE *m = &ri.data.mouse;
    if (m->usFlags & MOUSE_ATTRIBUTES_CHANGED) return;          /* then there is nothing else in it */
    plugged(dev);
    if (m->usFlags & MOUSE_MOVE_ABSOLUTE) {
        bool all = m->usFlags & MOUSE_VIRTUAL_DESKTOP;          /* across all screens, and not only the first one */
        gun_rect r = { all ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0, all ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0,
            GetSystemMetrics(all ? SM_CXVIRTUALSCREEN : SM_CXSCREEN), GetSystemMetrics(all ? SM_CYVIRTUALSCREEN : SM_CYSCREEN) };
        guns_point(dev, m->lLastX, m->lLastY, r);
    } else if (m->lLastX || m->lLastY) guns_move(dev, m->lLastX * speed, m->lLastY * speed);
    static const struct { USHORT down, up; unsigned button; } map[] = { { RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, GUN_TRIGGER }, { RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, GUN_RIGHT },
        { RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, GUN_MIDDLE }, { RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, GUN_4 }, { RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, GUN_5 } };
    unsigned down = 0, up = 0;
    for (int i = 0; i < 5; i++) { if (m->usButtonFlags & map[i].down) down |= map[i].button; if (m->usButtonFlags & map[i].up) up |= map[i].button; }
    if (down | up) guns_press(dev, down, up);
}
#endif
