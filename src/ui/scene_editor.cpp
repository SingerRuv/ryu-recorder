#include "scene_editor.h"

#include <windowsx.h>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace {

const int kHandle = 16;

struct EditorState {
    bool done = false;
    bool ok = false;
    RECT canvas = {};
    int width = 0;
    int height = 0;
    OverlayPlacement camera;
    OverlayPlacement window;
    RECT cameraRect = {};
    RECT windowRect = {};
    int target = -1;  // 0 = camara, 1 = ventana
    bool resizing = false;
    POINT grab = {};
};

EditorState g_state;

int Clamp(int value, int minValue, int maxValue) {
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

int SidePixels(const OverlayPlacement& placement, int height) {
    int side = static_cast<int>(placement.side * height + 0.5f);
    const int maxSide = g_state.width < g_state.height ? g_state.width : g_state.height;
    return Clamp(side, 48, maxSide);
}

RECT RectOf(const OverlayPlacement& placement) {
    const int side = SidePixels(placement, g_state.height);
    const int left = Clamp(static_cast<int>(placement.x * g_state.width + 0.5f), 0,
                           g_state.width - side);
    const int top = Clamp(static_cast<int>(placement.y * g_state.height + 0.5f), 0,
                          g_state.height - side);
    RECT rect = { left, top, left + side, top + side };
    return rect;
}

void Recompute() {
    if (g_state.camera.active) g_state.cameraRect = RectOf(g_state.camera);
    if (g_state.window.active) g_state.windowRect = RectOf(g_state.window);
}

bool Contains(const RECT& rect, POINT point) {
    return point.x >= rect.left && point.x <= rect.right && point.y >= rect.top &&
           point.y <= rect.bottom;
}

bool HandleContains(const RECT& rect, POINT point) {
    const RECT handle = { rect.right - kHandle, rect.bottom - kHandle, rect.right,
                          rect.bottom };
    return Contains(handle, point);
}

void DrawPlacement(HDC dc, const RECT& rect, const wchar_t* label, COLORREF fill,
                   COLORREF border) {
    HBRUSH brush = CreateSolidBrush(fill);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);

    HBRUSH edge = CreateSolidBrush(border);
    for (int i = 0; i < 3; ++i) {
        RECT line = rect;
        InflateRect(&line, -i, -i);
        FrameRect(dc, &line, edge);
    }
    DeleteObject(edge);

    RECT tag = { rect.left, rect.top - 24, rect.left + 110, rect.top };
    HBRUSH tagBrush = CreateSolidBrush(border);
    FillRect(dc, &tag, tagBrush);
    DeleteObject(tagBrush);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    HGDIOBJ oldFont = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    DrawTextW(dc, label, -1, &tag, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);

    const RECT handle = { rect.right - kHandle, rect.bottom - kHandle, rect.right,
                          rect.bottom };
    HBRUSH handleBrush = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(dc, &handle, handleBrush);
    DeleteObject(handleBrush);
    HBRUSH handleEdge = CreateSolidBrush(RGB(20, 20, 20));
    FrameRect(dc, &handle, handleEdge);
    DeleteObject(handleEdge);
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_LBUTTONDOWN: {
        const POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        g_state.target = -1;
        g_state.resizing = false;

        // La ventana se dibuja encima de la camara: se prueba primero.
        if (g_state.window.active &&
            (HandleContains(g_state.windowRect, point) ||
             Contains(g_state.windowRect, point))) {
            g_state.target = 1;
            g_state.resizing = HandleContains(g_state.windowRect, point);
        } else if (g_state.camera.active &&
                   (HandleContains(g_state.cameraRect, point) ||
                    Contains(g_state.cameraRect, point))) {
            g_state.target = 0;
            g_state.resizing = HandleContains(g_state.cameraRect, point);
        }

        if (g_state.target >= 0) {
            g_state.grab = point;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (g_state.target < 0) return 0;
        const int dx = GET_X_LPARAM(lParam) - g_state.grab.x;
        const int dy = GET_Y_LPARAM(lParam) - g_state.grab.y;
        OverlayPlacement& placement = g_state.target == 0 ? g_state.camera : g_state.window;
        RECT& rect = g_state.target == 0 ? g_state.cameraRect : g_state.windowRect;

        if (g_state.resizing) {
            int side = rect.right - rect.left + (dx > dy ? dx : dy);
            const int maxSide = g_state.width < g_state.height ? g_state.width
                                                               : g_state.height;
            side = Clamp(side, 48, maxSide);
            const int available = (g_state.width - rect.left) < (g_state.height - rect.top)
                                      ? (g_state.width - rect.left)
                                      : (g_state.height - rect.top);
            if (side > available) side = available;
            rect.right = rect.left + side;
            rect.bottom = rect.top + side;
        } else {
            const int side = rect.right - rect.left;
            rect.left = Clamp(rect.left + dx, 0, g_state.width - side);
            rect.top = Clamp(rect.top + dy, 0, g_state.height - side);
            rect.right = rect.left + side;
            rect.bottom = rect.top + side;
        }

        g_state.grab.x = GET_X_LPARAM(lParam);
        g_state.grab.y = GET_Y_LPARAM(lParam);
        placement.x = rect.left / static_cast<float>(g_state.width);
        placement.y = rect.top / static_cast<float>(g_state.height);
        placement.side = (rect.right - rect.left) / static_cast<float>(g_state.height);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_LBUTTONUP:
        if (g_state.target >= 0) {
            g_state.target = -1;
            g_state.resizing = false;
            ReleaseCapture();
        }
        return 0;

    case WM_RBUTTONDOWN:
        g_state.ok = false;
        g_state.done = true;
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_RETURN) {
            g_state.ok = true;
            g_state.done = true;
        } else if (wParam == VK_ESCAPE) {
            g_state.ok = false;
            g_state.done = true;
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);

        RECT client = {};
        GetClientRect(hwnd, &client);
        HBRUSH dark = CreateSolidBrush(RGB(12, 14, 18));
        FillRect(dc, &client, dark);
        DeleteObject(dark);

        if (g_state.window.active) {
            DrawPlacement(dc, g_state.windowRect, L"Ventana", RGB(32, 62, 48),
                          RGB(70, 200, 120));
        }
        if (g_state.camera.active) {
            DrawPlacement(dc, g_state.cameraRect, L"C\u00E1mara", RGB(40, 52, 82),
                          RGB(90, 160, 255));
        }

        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(235, 235, 235));
        HGDIOBJ oldFont = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        RECT hint = { 0, 8, client.right, 30 };
        DrawTextW(dc,
                  L"Arrastra para mover  -  esquina para el tama\u00F1o  -  Enter guardar  -  "
                  L"Esc cancelar",
                  -1, &hint, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, oldFont);

        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

bool PlaceOverlays(HWND owner, const RECT& canvas, OverlayPlacement& camera,
                   OverlayPlacement& overlayWindow) {
    if (!camera.active && !overlayWindow.active) return false;
    if (canvas.right - canvas.left < 64 || canvas.bottom - canvas.top < 64) return false;

    g_state = EditorState();
    g_state.canvas = canvas;
    g_state.width = canvas.right - canvas.left;
    g_state.height = canvas.bottom - canvas.top;
    g_state.camera = camera;
    g_state.window = overlayWindow;
    Recompute();

    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"RyuSceneWnd";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                                L"RyuSceneWnd", L"Colocar superposiciones", WS_POPUP,
                                canvas.left, canvas.top, g_state.width, g_state.height,
                                owner, nullptr, instance, nullptr);
    if (!hwnd) return false;

    SetLayeredWindowAttributes(hwnd, 0, 120, LWA_ALPHA);
    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);

    MSG msg;
    while (!g_state.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DestroyWindow(hwnd);

    if (!g_state.ok) return false;
    if (camera.active) camera = g_state.camera;
    if (overlayWindow.active) overlayWindow = g_state.window;
    return true;
}
