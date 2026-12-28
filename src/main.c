#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <timeapi.h>
#include "app.h"
#include "sound.h"

static HWND win;
static HDC mem;
static HBITMAP dib;
static Bmp screen;
static bool full, sizing;
static WINDOWPLACEMENT place = {.length = sizeof place};
static LARGE_INTEGER freq, last;

static bool resize_buffer(int w, int h)
{
    if (w < 1 || h < 1) return false;
    if (dib && w == screen.w && h == screen.h) return true;
    BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0}};
    void *px;
    HBITMAP b = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &px, NULL, 0);
    if (!b) return false;
    if (!mem) mem = CreateCompatibleDC(NULL);
    SelectObject(mem, b);
    if (dib) DeleteObject(dib);
    dib = b;
    screen = (Bmp){w, h, px};
    return true;
}

static void render(void)
{
    RECT r;
    GetClientRect(win, &r);
    if (IsIconic(win) || !resize_buffer(r.right, r.bottom)) return;
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    double dt = (double)(t.QuadPart - last.QuadPart) / (double)freq.QuadPart;
    last = t;
    GdiFlush();
    app_frame(&screen, dt);
    HDC dc = GetDC(win);
    BitBlt(dc, 0, 0, screen.w, screen.h, mem, 0, 0, SRCCOPY);
    ReleaseDC(win, dc);
}

static void set_full(bool on)
{
    if (on == full) return;
    full = on;
    LONG st = GetWindowLongW(win, GWL_STYLE);
    if (on) {
        MONITORINFO mi = {.cbSize = sizeof mi};
        GetWindowPlacement(win, &place);
        GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(win, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(win, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
            mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
    } else {
        SetWindowLongW(win, GWL_STYLE, st | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(win, &place);
        SetWindowPos(win, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_MOUSEMOVE: app_mouse(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), false, false); return 0;
    case WM_LBUTTONDOWN: SetCapture(w); app_mouse(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), true, false); return 0;
    case WM_LBUTTONUP: ReleaseCapture(); app_mouse(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), false, true); return 0;
    case WM_MOUSEWHEEL: app_wheel(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1); return 0;
    case WM_KEYDOWN:
        if (wp == VK_F11) { if (!(lp & 1 << 30)) set_full(!full); return 0; }
        if (wp >= VK_NUMPAD0 && wp <= VK_NUMPAD9) wp = '0' + (wp - VK_NUMPAD0);
        if ((lp & 1 << 30) && !(wp >= VK_LEFT && wp <= VK_DOWN)) return 0;    /* a held key acts once */
        app_key((int)wp);
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN) { set_full(!full); return 0; }
        break;
    case WM_SYSCHAR: if (wp == VK_RETURN) return 0; break;
    case WM_GETMINMAXINFO: ((MINMAXINFO *)lp)->ptMinTrackSize = (POINT){800, 490}; return 0;
    case WM_ENTERSIZEMOVE: sizing = true; SetTimer(w, 1, 33, NULL); return 0;
    case WM_EXITSIZEMOVE: sizing = false; KillTimer(w, 1); return 0;
    case WM_TIMER: {                  /* keep the game alive while the window is dragged */
        RECT r;
        GetClientRect(w, &r);
        if (r.right == screen.w && r.bottom == screen.h) render();
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r;
        HDC dc = BeginPaint(w, &ps);
        GetClientRect(w, &r);
        if (dib) {
            SetStretchBltMode(dc, COLORONCOLOR);
            StretchBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, screen.w, screen.h, SRCCOPY);
        }
        EndPaint(w, &ps);
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)lp;
        SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_CLOSE: if (app_ask_close()) DestroyWindow(w); return 0;
    case WM_ENDSESSION: if (wp) app_save(); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    default: break;
    }
    return DefWindowProcW(w, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    (void)prev; (void)cmd;
    /* Two copies would overwrite each other's bankroll. */
    CreateMutexW(NULL, FALSE, L"Local\\CARDEM");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"CARDEM", NULL);
        if (other) { if (IsIconic(other)) ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); }
        return 0;
    }
    wchar_t path[MAX_PATH + 40] = L"";
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, path) == S_OK) {
        lstrcatW(path, L"\\CARDEM");
        CreateDirectoryW(path, NULL);
        lstrcatW(path, L"\\profile.txt");
    } else path[0] = 0;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    snd_init();
    app_init(path);

    WNDCLASSEXW wc = {.cbSize = sizeof wc, .lpfnWndProc = proc, .hInstance = inst, .lpszClassName = L"CARDEM",
        .hCursor = LoadCursorW(NULL, IDC_ARROW), .hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1))};
    RegisterClassExW(&wc);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = (wa.right - wa.left) * 9 / 10, wh = ww * 9 / 16 + 32;
    if (wh > (wa.bottom - wa.top) * 95 / 100) { wh = (wa.bottom - wa.top) * 95 / 100; ww = (wh - 32) * 16 / 9; }
    win = CreateWindowExW(0, L"CARDEM", L"CARDEM", WS_OVERLAPPEDWINDOW, wa.left + (wa.right - wa.left - ww) / 2,
        wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, NULL, NULL, inst, NULL);
    if (!win) return 1;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(win, 20, &dark, sizeof dark);       /* dark title bar */
    render();
    ShowWindow(win, show);
    timeBeginPeriod(1);

    for (MSG m;;) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { timeEndPeriod(1); app_save(); snd_close(); return 0; }
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (!IsWindow(win)) continue;
        if (IsIconic(win)) { QueryPerformanceCounter(&last); WaitMessage(); continue; }
        render();
        if (app_wants_fullscreen()) set_full(!full);
        if (app_wants_close()) { DestroyWindow(win); continue; }
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        double used = (double)(t.QuadPart - last.QuadPart) / (double)freq.QuadPart;
        int ms = (int)((app_busy() ? 1.0 / 60 : 1.0 / 12) * 1000 - used * 1000);
        if (ms > 0) MsgWaitForMultipleObjects(0, NULL, FALSE, (DWORD)ms, QS_ALLINPUT);
    }
}
