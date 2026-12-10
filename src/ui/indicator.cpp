#include "indicator.h"

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace {
const int BAND = 6;
const COLORREF KEY_COLOR = RGB(1, 2, 3);

COLORREF StateColor(Indicator::State state) {
    switch (state) {
    case Indicator::State::Recording: return RGB(214, 48, 49);
    case Indicator::State::Paused:    return RGB(240, 200, 50);
    default:                          return RGB(120, 120, 120);
    }
}

const wchar_t* StateLabel(Indicator::State state) {
    switch (state) {
    case Indicator::State::Recording: return L"REC";
    case Indicator::State::Paused:    return L"II";
    default:                          return L"\u25A0";
    }
}

Indicator* g_self = nullptr;
}  // namespace

LRESULT CALLBACK Indicator::WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg != WM_PAINT || !g_self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);

    RECT client = {};
    GetClientRect(hwnd, &client);

    HBRUSH key = CreateSolidBrush(KEY_COLOR);
    FillRect(dc, &client, key);

    RECT region = g_self->region_;
    OffsetRect(&region, -g_self->ring_.left, -g_self->ring_.top);

    RECT ring = { 0, 0, g_self->ring_.right - g_self->ring_.left,
                  g_self->ring_.bottom - g_self->ring_.top };

    HBRUSH brush = CreateSolidBrush(StateColor(g_self->state_));
    FillRect(dc, &ring, brush);
    FillRect(dc, &region, key);

    // El texto solo se dibuja cuando la ventana esta excluida de la captura;
    // si no, se quedaria dentro del video.
    if (g_self->excluded_) {
        RECT badge = { region.left + 10, region.top + 10, region.left + 96, region.top + 38 };
        FillRect(dc, &badge, brush);

        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        HGDIOBJ oldFont = SelectObject(dc, g_self->font_);
        DrawTextW(dc, StateLabel(g_self->state_), -1, &badge,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, oldFont);
    }

    DeleteObject(brush);
    DeleteObject(key);
    EndPaint(hwnd, &ps);
    return 0;
}

bool Indicator::Create(HINSTANCE instance) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Indicator::WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"RyuIndicatorWnd";
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"RyuIndicatorWnd", L"Ryu Indicator", WS_POPUP,
        0, 0, 10, 10, nullptr, nullptr, instance, nullptr);
    if (!hwnd_) return false;

    SetLayeredWindowAttributes(hwnd_, KEY_COLOR, 0, LWA_COLORKEY);

    font_ = CreateFontW(-16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    excluded_ = SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE) != FALSE;
    g_self = this;
    return true;
}

void Indicator::Destroy() {
    g_self = nullptr;
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void Indicator::SetState(State state, const RECT& regionScreen) {
    const bool same = state == state_ && EqualRect(&regionScreen, &region_);
    state_ = state;
    region_ = regionScreen;
    if (!hwnd_ || same) return;

    // La ventana es solo el marco: no cubre todo el escritorio.
    ring_ = region_;
    InflateRect(&ring_, BAND, BAND);
    const int width = ring_.right - ring_.left;
    const int height = ring_.bottom - ring_.top;

    SetWindowPos(hwnd_, HWND_TOPMOST, ring_.left, ring_.top, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(hwnd_, nullptr, TRUE);
    UpdateWindow(hwnd_);
}

void Indicator::Hide() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}
