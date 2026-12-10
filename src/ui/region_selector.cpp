#include "region_selector.h"

#include <windowsx.h>
#include <cstdio>

namespace {

struct DragState {
    bool done = false;
    bool ok = false;
    bool dragging = false;
    POINT start = {};
    POINT current = {};
    RECT resultScreen = {};
};

DragState g_drag;
int g_originX = 0;
int g_originY = 0;

RECT SelectionRect() {
    RECT r = {};
    r.left = min(g_drag.start.x, g_drag.current.x);
    r.top = min(g_drag.start.y, g_drag.current.y);
    r.right = max(g_drag.start.x, g_drag.current.x);
    r.bottom = max(g_drag.start.y, g_drag.current.y);
    return r;
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_LBUTTONDOWN: {
        g_drag.dragging = true;
        g_drag.start.x = GET_X_LPARAM(lParam);
        g_drag.start.y = GET_Y_LPARAM(lParam);
        g_drag.current = g_drag.start;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g_drag.dragging) return 0;
        g_drag.current.x = GET_X_LPARAM(lParam);
        g_drag.current.y = GET_Y_LPARAM(lParam);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!g_drag.dragging) return 0;
        g_drag.dragging = false;
        ReleaseCapture();
        RECT sel = SelectionRect();
        const int w = sel.right - sel.left;
        const int h = sel.bottom - sel.top;
        if (w >= 16 && h >= 16) {
            sel.left += g_originX;
            sel.right += g_originX;
            sel.top += g_originY;
            sel.bottom += g_originY;
            g_drag.resultScreen = sel;
            g_drag.ok = true;
        }
        g_drag.done = true;
        return 0;
    }
    case WM_RBUTTONDOWN:
    case WM_KEYDOWN:
        if (msg == WM_RBUTTONDOWN || wParam == VK_ESCAPE) {
            g_drag.ok = false;
            g_drag.done = true;
            return 0;
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);

        RECT client = {};
        GetClientRect(hwnd, &client);
        HBRUSH dark = CreateSolidBrush(RGB(16, 16, 20));
        FillRect(dc, &client, dark);
        DeleteObject(dark);

        RECT sel = SelectionRect();
        if (g_drag.dragging && sel.right > sel.left && sel.bottom > sel.top) {
            HBRUSH border = CreateSolidBrush(RGB(255, 255, 255));
            FrameRect(dc, &sel, border);
            DeleteObject(border);

            wchar_t label[64];
            swprintf_s(label, L"%d x %d", sel.right - sel.left, sel.bottom - sel.top);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            HGDIOBJ oldFont = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
            DrawTextW(dc, label, -1, &sel, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, oldFont);
        } else {
            const wchar_t* hint = L"Arrastra para elegir la zona  -  Esc para cancelar";
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(230, 230, 230));
            HGDIOBJ oldFont = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
            DrawTextW(dc, hint, -1, &client, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, oldFont);
        }

        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

bool SelectRegion(HWND owner, RECT& screenRect) {
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    wc.lpszClassName = L"RyuRegionWnd";
    RegisterClassExW(&wc);

    g_drag = DragState();
    g_originX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    g_originY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                                L"RyuRegionWnd", L"Elegir region", WS_POPUP,
                                g_originX, g_originY, vw, vh,
                                owner, nullptr, instance, nullptr);
    if (!hwnd) return false;

    SetLayeredWindowAttributes(hwnd, 0, 130, LWA_ALPHA);
    ShowWindow(hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);

    MSG msg;
    while (!g_drag.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DestroyWindow(hwnd);

    if (!g_drag.ok) return false;
    screenRect = g_drag.resultScreen;
    return true;
}
