#include "source_picker.h"

#include <windowsx.h>

#include <memory>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

using namespace Gdiplus;

namespace {

const unsigned kPanelBg = 0x1A1D24;
const unsigned kPillBg = 0x2E323C;
const unsigned kAccent = 0x4DA3FF;
const unsigned kText = 0xE6E6E6;
const unsigned kTextDim = 0x8A909C;
const int kPadding = 16;

SourcePicker* g_picker = nullptr;

void DrawPill(Graphics& g, const RECT& r, const std::wstring& text, bool selected,
              const Font& font) {
    const RectF rect(static_cast<float>(r.left), static_cast<float>(r.top),
                     static_cast<float>(r.right - r.left),
                     static_cast<float>(r.bottom - r.top));
    gfx::FillRound(g, rect, 13.0f, gfx::Hex(selected ? kAccent : kPillBg));
    gfx::DrawLabel(g, text, rect, font, gfx::Hex(selected ? 0xFFFFFF : 0xC8CDD6),
                   StringAlignmentCenter);
}

void DrawBox(Graphics& g, const RECT& r, const std::wstring& text, bool enabled,
             const Font& font) {
    const RectF rect(static_cast<float>(r.left), static_cast<float>(r.top),
                     static_cast<float>(r.right - r.left),
                     static_cast<float>(r.bottom - r.top));
    gfx::FillRound(g, rect, 13.0f, gfx::Hex(kPillBg));

    StringFormat format;
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    format.SetAlignment(StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(gfx::Hex(enabled ? 0xC8CDD6 : 0x6B7280));
    const RectF inner(rect.X + 12, rect.Y, rect.Width - 24, rect.Height);
    g.DrawString(text.c_str(), -1, &font, inner, &format, &brush);
}

std::wstring OrPlaceholder(const std::wstring& text, const wchar_t* placeholder) {
    return text.empty() ? std::wstring(placeholder) : text;
}

}  // namespace

SourcePicker* SourcePicker::Self() { return g_picker; }

bool SourcePicker::Create(HINSTANCE instance, const Actions& actions) {
    actions_ = actions;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SourcePicker::WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"RyuSourceWnd";
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                            L"RyuSourceWnd", L"Modo avanzado", WS_POPUP,
                            0, 0, width_, height_, nullptr, nullptr, instance, nullptr);
    if (!hwnd_) return false;

    SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE);

    family_ = new FontFamily(L"Segoe UI");
    font_ = new Font(family_, 14.0f, FontStyleRegular, UnitPixel);
    fontSmall_ = new Font(family_, 12.0f, FontStyleRegular, UnitPixel);
    fontTitle_ = new Font(family_, 16.0f, FontStyleBold, UnitPixel);

    if (!surface_.Create(width_, height_)) return false;

    cameraRect_ = { 112, 122, 168, 150 };
    cameraDeviceRect_ = { 176, 122, width_ - kPadding, 150 };
    windowRect_ = { 112, 160, 168, 188 };
    windowPickRect_ = { 176, 160, width_ - kPadding, 188 };
    placeRect_ = { kPadding, 208, width_ - kPadding, 244 };
    closeRect_ = { width_ - 44, 8, width_ - kPadding, 34 };

    g_picker = this;
    return true;
}

void SourcePicker::Destroy() {
    g_picker = nullptr;
    surface_.Destroy();
    delete font_;
    delete fontSmall_;
    delete fontTitle_;
    delete family_;
    font_ = fontSmall_ = fontTitle_ = nullptr;
    family_ = nullptr;
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool SourcePicker::IsOpen() const {
    return hwnd_ && IsWindowVisible(hwnd_);
}

void SourcePicker::Update(const std::wstring& source, bool camera,
                          const std::wstring& cameraName, bool overlayWindow,
                          const std::wstring& windowName, bool recording) {
    source_ = source;
    camera_ = camera;
    cameraName_ = cameraName;
    overlayWindow_ = overlayWindow;
    windowName_ = windowName;
    recording_ = recording;
    if (IsOpen()) Paint();
}

void SourcePicker::Open(POINT anchor, const std::wstring& source, bool camera,
                        const std::wstring& cameraName, bool overlayWindow,
                        const std::wstring& windowName, bool recording) {
    if (!hwnd_) return;
    Update(source, camera, cameraName, overlayWindow, windowName, recording);

    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);

    int x = anchor.x - width_ / 2;
    int y = anchor.y + 8;
    if (x < work.left) x = work.left;
    if (x + width_ > work.right) x = work.right - width_;
    if (y + height_ > work.bottom) y = anchor.y - height_ - 8;
    if (y < work.top) y = work.top;

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width_, height_, SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd_);
    Paint();
}

void SourcePicker::Close() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void SourcePicker::Paint() {
    if (!surface_.canvas) return;
    Graphics& g = *surface_.canvas;
    g.Clear(Color(0, 0, 0, 0));

    gfx::FillRound(g, RectF(0, 0, static_cast<float>(width_), static_cast<float>(height_)),
                   14.0f, gfx::Hex(kPanelBg));
    gfx::StrokeRound(g, RectF(0.5f, 0.5f, width_ - 1.0f, height_ - 1.0f), 14.0f, 1.0f,
                     gfx::Hex(0x2A2E37));

    gfx::DrawLabel(g, L"Modo avanzado", RectF(kPadding, 10, 220, 26), *fontTitle_,
                   gfx::Hex(kText), StringAlignmentNear);

    const RectF closeRect(static_cast<float>(closeRect_.left),
                          static_cast<float>(closeRect_.top),
                          static_cast<float>(closeRect_.right - closeRect_.left),
                          static_cast<float>(closeRect_.bottom - closeRect_.top));
    gfx::DrawLabel(g, L"\u00D7", closeRect, *fontTitle_, gfx::Hex(kTextDim),
                   StringAlignmentCenter);

    gfx::DrawLabel(g, L"Fuente principal", RectF(kPadding, 42, 220, 18), *fontSmall_,
                   gfx::Hex(kTextDim), StringAlignmentNear);
    DrawBox(g, { kPadding, 62, width_ - kPadding, 92 }, source_, true, *font_);

    gfx::DrawLabel(g, L"Superposiciones", RectF(kPadding, 100, 220, 18), *fontSmall_,
                   gfx::Hex(kTextDim), StringAlignmentNear);

    gfx::DrawLabel(g, L"C\u00E1mara", RectF(kPadding, cameraRect_.top, 90, 28), *font_,
                   gfx::Hex(kText), StringAlignmentNear);
    DrawPill(g, cameraRect_, camera_ ? L"S\u00ED" : L"No", camera_, *font_);
    DrawBox(g, cameraDeviceRect_, OrPlaceholder(cameraName_, L"Predeterminada"), camera_,
            *fontSmall_);

    gfx::DrawLabel(g, L"Ventana", RectF(kPadding, windowRect_.top, 90, 28), *font_,
                   gfx::Hex(kText), StringAlignmentNear);
    DrawPill(g, windowRect_, overlayWindow_ ? L"S\u00ED" : L"No", overlayWindow_, *font_);
    DrawBox(g, windowPickRect_, OrPlaceholder(windowName_, L"Elige una ventana"),
            overlayWindow_, *fontSmall_);

    const bool canPlace = camera_ || overlayWindow_;
    const RectF place(static_cast<float>(placeRect_.left),
                      static_cast<float>(placeRect_.top),
                      static_cast<float>(placeRect_.right - placeRect_.left),
                      static_cast<float>(placeRect_.bottom - placeRect_.top));
    gfx::FillRound(g, place, 12.0f, gfx::Hex(canPlace ? kAccent : 0x262B34));
    gfx::DrawLabel(g, L"Colocar superposiciones", place, *font_,
                   gfx::Hex(canPlace ? 0xFFFFFF : 0x6B7280), StringAlignmentCenter);

    gfx::DrawLabel(g, L"Cuadrado 1:1 \u00B7 arrastra para mover y la esquina para el tama\u00F1o",
                   RectF(kPadding, 250, width_ - kPadding * 2, 18), *fontSmall_,
                   gfx::Hex(kTextDim), StringAlignmentNear);
    if (recording_) {
        gfx::DrawLabel(g, L"Se aplica a la siguiente grabaci\u00F3n.",
                       RectF(kPadding, 268, width_ - kPadding * 2, 18), *fontSmall_,
                       gfx::Hex(0xC8A24D), StringAlignmentNear);
    }

    surface_.Push(hwnd_);
}

SourcePicker::Target SourcePicker::HitTest(POINT point) const {
    auto inside = [&](const RECT& r) {
        return point.x >= r.left && point.x <= r.right && point.y >= r.top &&
               point.y <= r.bottom;
    };
    if (inside(closeRect_)) return Target::Close;
    if (inside(cameraRect_)) return Target::Camera;
    if (inside(cameraDeviceRect_)) return Target::CameraDevice;
    if (inside(windowRect_)) return Target::Window;
    if (inside(windowPickRect_)) return Target::WindowPick;
    if (inside(placeRect_) && (camera_ || overlayWindow_)) return Target::Place;
    return Target::None;
}

LRESULT CALLBACK SourcePicker::WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SourcePicker* self = Self();
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) self->Close();
        return 0;

    case WM_LBUTTONUP: {
        const POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        switch (self->HitTest(point)) {
        case Target::Close:
            self->Close();
            break;
        case Target::Camera:
            if (self->actions_.onCameraToggle) self->actions_.onCameraToggle();
            break;
        case Target::CameraDevice:
            if (self->actions_.onCameraDevice) self->actions_.onCameraDevice();
            break;
        case Target::Window:
            if (self->actions_.onWindowToggle) self->actions_.onWindowToggle();
            break;
        case Target::WindowPick:
            if (self->actions_.onWindowPick) self->actions_.onWindowPick();
            break;
        case Target::Place:
            if (self->actions_.onPlace) self->actions_.onPlace();
            break;
        default:
            break;
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) self->Close();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
