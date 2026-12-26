/* Windows: Fenster mit Win32, Tastenanschläge mit SendInput. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "platform.h"

#include <windows.h>
#include <commctrl.h>
#include <stdlib.h>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
/* Modernes Aussehen der Bedienelemente */
#pragma comment(linker, "\"/manifestdependency:type='win32' \
name='Microsoft.Windows.Common-Controls' version='6.0.0.0' \
processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

enum { ID_EDIT = 100, ID_TYPE, ID_STOP, ID_STATUS };

static HWND window, edit, type_button, stop_button, status_label;
static int dpi = 96;

static int px(int value) { return MulDiv(value, dpi, 96); }

/* --- Zustand und Oberfläche ---------------------------------------- */

uint64_t platform_now_ms(void) { return GetTickCount64(); }

uint16_t *platform_get_text(size_t *len)
{
    const int capacity = GetWindowTextLengthW(edit) + 1;
    uint16_t *buffer = malloc((size_t)capacity * sizeof *buffer);
    if (buffer)
        *len = (size_t)GetWindowTextW(edit, (wchar_t *)buffer, capacity);
    return buffer;
}

void platform_clear_text(void) { SetWindowTextW(edit, L""); }

void platform_set_status(const char *utf8)
{
    wchar_t wide[128];
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, 128))
        SetWindowTextW(status_label, wide);
}

void platform_set_running(bool running)
{
    SetFocus(edit); /* bevor der fokussierte Button deaktiviert wird */
    EnableWindow(type_button, !running);
    EnableWindow(stop_button, running);
    SendMessageW(edit, EM_SETREADONLY, running, 0);
}

bool platform_can_type(void) { return true; }
void platform_begin_typing(void) {}

static bool key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

bool platform_escape_pressed(void)
{
    /* Bit 0: seit der letzten Abfrage gedrückt, auch wenn schon losgelassen */
    return (GetAsyncKeyState(VK_ESCAPE) & 0x8001) != 0;
}

bool platform_modifier_held(void)
{
    return key_down(VK_SHIFT) || key_down(VK_CONTROL) || key_down(VK_MENU) ||
           key_down(VK_LWIN) || key_down(VK_RWIN);
}

bool platform_self_active(void) { return GetForegroundWindow() == window; }

/* --- Tippen --------------------------------------------------------- */

static void add_key(INPUT *in, UINT *n, WORD vk, WORD scan, DWORD flags)
{
    INPUT *i = &in[(*n)++];
    ZeroMemory(i, sizeof *i);
    i->type = INPUT_KEYBOARD;
    i->ki.wVk = vk;
    i->ki.wScan = scan;
    i->ki.dwFlags = flags;
}

/* Sucht die echte Taste für ein Zeichen im Tastaturlayout des Zielfensters.
 * mods: Bit 0 = Umschalt, Bit 1 = Strg, Bit 2 = Alt (Strg+Alt = AltGr). */
static bool find_key(wchar_t ch, HKL layout, WORD *vk, WORD *scan, int *mods)
{
    const SHORT found = VkKeyScanExW(ch, layout);
    if (found == -1)
        return false;
    *vk = LOBYTE(found);
    *mods = HIBYTE(found);
    if (*mods & ~7 || ((*mods & 2) != 0) != ((*mods & 4) != 0))
        return false;
    *scan = (WORD)MapVirtualKeyExW(*vk, MAPVK_VK_TO_VSC, layout);

    /* Gegenprobe: Ergibt die Taste exakt dieses Zeichen (auch Groß/klein)?
     * Sortiert zugleich Tottasten wie ^ und ` aus.
     * Flag 4: Tastaturzustand des Systems nicht verändern. */
    BYTE keys[256] = { 0 };
    wchar_t out[8];
    if (*mods & 1) keys[VK_SHIFT] = 0x80;
    if (*mods & 2) keys[VK_CONTROL] = 0x80;
    if (*mods & 4) keys[VK_MENU] = 0x80;
    return ToUnicodeEx(*vk, *scan, keys, out, 8, 4, layout) == 1 && out[0] == ch;
}

bool platform_type(const uint16_t *units, size_t count)
{
    INPUT in[8];
    UINT n = 0;
    WORD vk = 0, scan = 0;
    int mods = 0;
    bool real_key;

    if (units[0] == '\n' || units[0] == '\t') {
        vk = units[0] == '\n' ? VK_RETURN : VK_TAB;
        scan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        real_key = true;
    } else {
        /* Feststelltaste würde Groß und klein vertauschen. Dann Unicode
         * senden, das ist davon unabhängig. */
        const bool caps_lock = (GetKeyState(VK_CAPITAL) & 1) != 0;
        const DWORD thread =
            GetWindowThreadProcessId(GetForegroundWindow(), NULL);
        real_key = count == 1 && !caps_lock &&
                   find_key(units[0], GetKeyboardLayout(thread),
                            &vk, &scan, &mods);
    }

    if (real_key) {
        const bool shift = (mods & 1) != 0, altgr = (mods & 2) != 0;
        if (shift) add_key(in, &n, VK_LSHIFT, 0x2A, 0);
        if (altgr) {
            add_key(in, &n, VK_LCONTROL, 0x1D, 0);
            add_key(in, &n, VK_RMENU, 0x38, KEYEVENTF_EXTENDEDKEY);
        }
        add_key(in, &n, vk, scan, 0);
        add_key(in, &n, vk, scan, KEYEVENTF_KEYUP);
        if (altgr) {
            add_key(in, &n, VK_RMENU, 0x38,
                    KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP);
            add_key(in, &n, VK_LCONTROL, 0x1D, KEYEVENTF_KEYUP);
        }
        if (shift) add_key(in, &n, VK_LSHIFT, 0x2A, KEYEVENTF_KEYUP);
    } else {
        for (size_t i = 0; i < count; i++)
            add_key(in, &n, 0, units[i], KEYEVENTF_UNICODE);
        for (size_t i = 0; i < count; i++)
            add_key(in, &n, 0, units[i], KEYEVENTF_UNICODE | KEYEVENTF_KEYUP);
    }
    return SendInput(n, in, sizeof in[0]) == n;
}

/* --- Fenster -------------------------------------------------------- */

static HWND add_control(const wchar_t *cls, const wchar_t *label, DWORD style,
                        DWORD ex_style, int id, HFONT font)
{
    HWND control = CreateWindowExW(ex_style, cls, label,
                                   WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                                   window, (HMENU)(INT_PTR)id,
                                   GetModuleHandleW(NULL), NULL);
    SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    return control;
}

static void layout_controls(int width, int height)
{
    const int gap = px(10), bw = px(90), bh = px(28);
    const int row = height - gap - bh;
    MoveWindow(edit, gap, gap, width - 2 * gap, row - 2 * gap, TRUE);
    MoveWindow(stop_button, width - gap - bw, row, bw, bh, TRUE);
    MoveWindow(type_button, width - 2 * (gap + bw), row, bw, bh, TRUE);
    MoveWindow(status_label, gap, row, width - 2 * (gap + bw) - 2 * gap, bh,
               TRUE);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        layout_controls(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = px(460);
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = px(220);
        return 0;
    case WM_SETFOCUS:
        SetFocus(edit);
        return 0;
    case WM_TIMER:
        app_tick();
        return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) == ID_TYPE) app_start();
        if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) == ID_STOP) app_stop();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int platform_run(void)
{
    SetProcessDPIAware();
    InitCommonControls();
    HDC screen = GetDC(NULL);
    dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = window_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"copytyper";
    if (!RegisterClassW(&wc))
        return 1;

    window = CreateWindowExW(0, wc.lpszClassName, L"copytyper",
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, px(580), px(380),
                             NULL, NULL, wc.hInstance, NULL);
    if (!window)
        return 1;

    NONCLIENTMETRICSW metrics = { 0 };
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
    HFONT font = CreateFontIndirectW(&metrics.lfMessageFont);

    edit = add_control(L"EDIT", L"",
                       WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL,
                       WS_EX_CLIENTEDGE, ID_EDIT, font);
    type_button = add_control(L"BUTTON", L"Type!", 0, 0, ID_TYPE, font);
    stop_button = add_control(L"BUTTON", L"Stop", WS_DISABLED, 0, ID_STOP, font);
    status_label = add_control(L"STATIC", L"Text einf\u00FCgen, dann Type! klicken",
                               SS_CENTERIMAGE | SS_ENDELLIPSIS, 0, ID_STATUS,
                               font);
    SendMessageW(edit, EM_SETLIMITTEXT, 0, 0); /* 0 = größtmögliche Länge */

    RECT client;
    GetClientRect(window, &client);
    layout_controls(client.right, client.bottom);
    ShowWindow(window, SW_SHOWDEFAULT);
    SetFocus(edit);
    SetTimer(window, 1, TICK_MS, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        /* Strg+A beherrscht das Textfeld nicht auf jeder Windows-Version. */
        if (msg.message == WM_KEYDOWN && msg.hwnd == edit && msg.wParam == 'A' &&
            GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0) {
            SendMessageW(edit, EM_SETSEL, 0, -1);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    DeleteObject(font);
    return 0;
}
