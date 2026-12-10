#include "bar.h"

#include <windowsx.h>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

using namespace Gdiplus;

namespace {

const int kWidth = 430;
const int kHeight = 56;

const unsigned kBarBg = 0x1E2128;
const unsigned kBtnBg = 0x2E323C;
const unsigned kBtnHover = 0x3A3F4B;
const unsigned kIconColor = 0xE6E6E6;
const unsigned kIconDim = 0x6E7480;
const unsigned kAccent = 0x4DA3FF;
const unsigned kRed = 0xD63031;
const unsigned kYellow = 0xF0C832;
const unsigned kGray = 0x7A7F8A;
const unsigned kText = 0xE6E6E6;

Bar* g_bar = nullptr;

RectF IconBox(const RectF& button) {
    const float size = 20.0f;
    return RectF(button.X + (button.Width - size) / 2.0f,
                 button.Y + (button.Height - size) / 2.0f, size, size);
}

}  // namespace

Bar* Bar::Self() { return g_bar; }

bool Bar::Create(HINSTANCE instance, const Actions& actions, int x, int y) {
    actions_ = actions;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Bar::WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"RyuBarWnd";
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"RyuBarWnd", L"Ryu Recorder", WS_POPUP,
        x, y, kWidth, kHeight, nullptr, nullptr, instance, nullptr);
    if (!hwnd_) return false;

    excluded_ = SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE) != FALSE;

    family_ = new FontFamily(L"Segoe UI");
    font_ = new Font(family_, 15.0f, FontStyleBold, UnitPixel);
    fontSmall_ = new Font(family_, 13.0f, FontStyleRegular, UnitPixel);

    if (!surface_.Create(kWidth, kHeight)) return false;

    g_bar = this;
    Layout();
    Paint();
    return true;
}

void Bar::Destroy() {
    g_bar = nullptr;
    surface_.Destroy();
    delete font_;
    delete fontSmall_;
    delete family_;
    font_ = nullptr;
    fontSmall_ = nullptr;
    family_ = nullptr;
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void Bar::SetState(State state, bool audio, bool cursor, bool mic, bool hasRegion) {
    if (state == state_ && audio == audio_ && cursor == cursorOn_ && mic == mic_ &&
        hasRegion == hasRegion_) {
        return;
    }
    state_ = state;
    audio_ = audio;
    cursorOn_ = cursor;
    mic_ = mic;
    hasRegion_ = hasRegion;
    Paint();
}

void Bar::SetTimerText(const std::wstring& text) {
    if (text == timerText_) return;
    timerText_ = text;
    Paint();
}

void Bar::SetHint(const std::wstring& text) {
    if (text == hint_) return;
    hint_ = text;
    if (state_ == State::Idle) Paint();
}

void Bar::Show(bool show) {
    if (!hwnd_) return;
    ShowWindow(hwnd_, show ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (show) {
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        Paint();
    }
}

RECT Bar::WindowRect() const {
    RECT r = {};
    if (hwnd_) GetWindowRect(hwnd_, &r);
    return r;
}

void Bar::Layout() {
    const float y = 9.0f;
    bounds_[IdBackground] = RectF(0, 0, static_cast<float>(kWidth), static_cast<float>(kHeight));
    bounds_[IdRecord] = RectF(32, y, 38, 38);
    bounds_[IdPause] = RectF(76, y, 38, 38);
    bounds_[IdRegion] = RectF(120, y, 38, 38);
    bounds_[IdAudio] = RectF(170, 13, 30, 30);
    bounds_[IdCursor] = RectF(204, 13, 30, 30);
    bounds_[IdMic] = RectF(238, 13, 30, 30);
    bounds_[IdSettings] = RectF(272, 13, 30, 30);
    bounds_[IdFolder] = RectF(306, 13, 30, 30);
}

int Bar::HitTest(POINT point) const {
    for (int id = IdRecord; id < IdBackground; ++id) {
        const RectF& r = bounds_[id];
        if (point.x >= r.X && point.x <= r.GetRight() &&
            point.y >= r.Y && point.y <= r.GetBottom()) {
            return id;
        }
    }
    return IdBackground;
}

void Bar::DrawIcon(int id, Graphics& g, const RectF& b) const {
    const bool dim = (id == IdPause && state_ == State::Idle);
    const Color color = gfx::Hex(dim ? kIconDim : kIconColor);
    SolidBrush brush(color);
    Pen pen(color, 1.8f);
    pen.SetLineJoin(LineJoinRound);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);

    const float cx = b.X + b.Width / 2.0f;
    const float cy = b.Y + b.Height / 2.0f;

    switch (id) {
    case IdRecord:
        if (state_ == State::Idle) {
            g.FillEllipse(&brush, RectF(cx - 7, cy - 7, 14, 14));
        } else {
            gfx::FillRound(g, RectF(cx - 6, cy - 6, 12, 12), 3.0f, Color(255, 255, 255));
        }
        break;
    case IdPause:
        gfx::FillRound(g, RectF(cx - 7, cy - 7, 4.5f, 14), 2.0f, color);
        gfx::FillRound(g, RectF(cx + 2.5f, cy - 7, 4.5f, 14), 2.0f, color);
        break;
    case IdRegion: {
        g.DrawRectangle(&pen, cx - 8.0f, cy - 7.0f, 16.0f, 14.0f);
        g.DrawLine(&pen, cx - 3, cy, cx + 3, cy);
        g.DrawLine(&pen, cx, cy - 3, cx, cy + 3);
        break;
    }
    case IdAudio: {
        GraphicsPath path;
        path.AddLine(cx - 8, cy - 3, cx - 4, cy - 3);
        path.AddLine(cx - 4, cy - 3, cx + 1, cy - 8);
        path.AddLine(cx + 1, cy - 8, cx + 1, cy + 8);
        path.AddLine(cx + 1, cy + 8, cx - 4, cy + 3);
        path.AddLine(cx - 4, cy + 3, cx - 8, cy + 3);
        path.CloseFigure();
        g.FillPath(&brush, &path);
        g.DrawArc(&pen, cx + 1.0f, cy - 7.0f, 12.0f, 14.0f, -55.0f, 110.0f);
        if (!audio_) g.DrawLine(&pen, cx - 9, cy + 9, cx + 8, cy - 9);
        break;
    }
    case IdCursor: {
        PointF arrow[4] = { PointF(cx - 5, cy - 9), PointF(cx - 5, cy + 7),
                            PointF(cx - 1, cy + 3), PointF(cx + 5, cy + 1) };
        g.FillPolygon(&brush, arrow, 4);
        if (!cursorOn_) g.DrawLine(&pen, cx - 9, cy + 9, cx + 8, cy - 9);
        break;
    }
    case IdMic: {
        gfx::FillRound(g, RectF(cx - 3.5f, cy - 9, 7, 10), 3.5f, color);
        GraphicsPath arc;
        arc.AddArc(cx - 7.0f, cy - 3.0f, 14.0f, 12.0f, 0.0f, 180.0f);
        g.DrawPath(&pen, &arc);
        g.DrawLine(&pen, cx, cy + 3, cx, cy + 9);
        if (!mic_) g.DrawLine(&pen, cx - 9, cy + 9, cx + 8, cy - 9);
        break;
    }
    case IdSettings: {
        const float xs[3] = { -3.0f, 3.0f, -1.0f };
        for (int i = 0; i < 3; ++i) {
            const float y = cy - 6 + i * 6;
            g.DrawLine(&pen, cx - 8, y, cx + 8, y);
            g.FillEllipse(&brush, RectF(cx + xs[i] - 2.5f, y - 2.5f, 5, 5));
        }
        break;
    }
    case IdFolder: {
        GraphicsPath path;
        path.AddLine(cx - 9, cy - 6, cx - 2, cy - 6);
        path.AddLine(cx - 2, cy - 6, cx - 0.5f, cy - 4);
        path.AddLine(cx - 0.5f, cy - 4, cx + 9, cy - 4);
        path.AddLine(cx + 9, cy - 4, cx + 9, cy + 6);
        path.AddLine(cx + 9, cy + 6, cx - 9, cy + 6);
        path.CloseFigure();
        g.DrawPath(&pen, &path);
        break;
    }
    default:
        break;
    }
}

void Bar::Paint() {
    if (!surface_.canvas) return;
    Graphics& g = *surface_.canvas;
    g.Clear(Color(0, 0, 0, 0));

    gfx::FillRound(g, RectF(0, 0, static_cast<float>(kWidth), static_cast<float>(kHeight)),
                   14.0f, gfx::Hex(kBarBg));
    gfx::StrokeRound(g, RectF(0.5f, 0.5f, kWidth - 1.0f, kHeight - 1.0f), 14.0f, 1.0f,
                     gfx::Hex(0x2A2E37));

    // Punto de estado.
    const unsigned dot = state_ == State::Recording ? kRed
                        : state_ == State::Paused    ? kYellow
                                                     : kGray;
    SolidBrush dotBrush(gfx::Hex(dot));
    g.FillEllipse(&dotBrush, RectF(14, 23, 10, 10));

    auto squareButton = [&](int id, unsigned base) {
        unsigned color = base;
        if (hover_ == id) color = kBtnHover;
        gfx::FillRound(g, bounds_[id], 9.0f, gfx::Hex(color));
        DrawIcon(id, g, IconBox(bounds_[id]));
    };

    squareButton(IdRecord, state_ == State::Recording || state_ == State::Paused ? kRed : kBtnBg);
    squareButton(IdPause, kBtnBg);
    squareButton(IdRegion, hasRegion_ ? 0x27405C : kBtnBg);

    auto iconButton = [&](int id, bool active) {
        if (hover_ == id) {
            gfx::FillRound(g, bounds_[id], 8.0f, gfx::Hex(kBtnHover));
        } else if (active) {
            gfx::FillRound(g, bounds_[id], 8.0f, gfx::Hex(kBtnBg));
        }
        DrawIcon(id, g, IconBox(bounds_[id]));
    };

    iconButton(IdAudio, audio_);
    iconButton(IdCursor, cursorOn_);
    iconButton(IdMic, mic_);
    iconButton(IdSettings, false);
    iconButton(IdFolder, false);

    const RectF textArea(348, 0, 74, static_cast<float>(kHeight));
    if (state_ == State::Idle) {
        gfx::DrawLabel(g, hint_, textArea, *fontSmall_, gfx::Hex(0x8A909C),
                       StringAlignmentFar);
    } else {
        const unsigned color = state_ == State::Paused ? kYellow : kText;
        gfx::DrawLabel(g, timerText_, textArea, *font_, gfx::Hex(color), StringAlignmentFar);
    }

    surface_.Push(hwnd_);
}

LRESULT CALLBACK Bar::WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    Bar* self = Self();
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_MOUSEMOVE: {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (self->dragging_) {
            POINT cursor = {};
            GetCursorPos(&cursor);
            SetWindowPos(hwnd, HWND_TOPMOST, cursor.x - self->dragOffsetX_,
                         cursor.y - self->dragOffsetY_, 0, 0,
                         SWP_NOSIZE | SWP_NOACTIVATE);
            return 0;
        }
        const int hit = self->HitTest(pt);
        if (hit != self->hover_) {
            self->hover_ = hit;
            self->Paint();
        }
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&track);
        return 0;
    }

    case WM_MOUSELEAVE:
        if (self->hover_ != IdNone) {
            self->hover_ = IdNone;
            self->Paint();
        }
        return 0;

    case WM_RBUTTONUP:
        if (self->actions_.onMenu) self->actions_.onMenu();
        return 0;

    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        const int hit = self->HitTest(pt);
        if (hit == IdBackground) {
            POINT cursor = {};
            GetCursorPos(&cursor);
            RECT r = self->WindowRect();
            self->dragOffsetX_ = cursor.x - r.left;
            self->dragOffsetY_ = cursor.y - r.top;
            self->dragging_ = true;
            SetCapture(hwnd);
        } else {
            self->pressed_ = hit;
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (self->dragging_) {
            self->dragging_ = false;
            ReleaseCapture();
            RECT r = self->WindowRect();
            if (self->actions_.onMoved) self->actions_.onMoved(r.left, r.top);
            return 0;
        }
        const int hit = self->HitTest(pt);
        const int pressed = self->pressed_;
        self->pressed_ = IdNone;
        if (pressed == IdNone || hit != pressed) return 0;

        switch (pressed) {
        case IdRecord: if (self->actions_.onRecord) self->actions_.onRecord(); break;
        case IdPause: if (self->actions_.onPause) self->actions_.onPause(); break;
        case IdRegion: if (self->actions_.onRegion) self->actions_.onRegion(); break;
        case IdAudio: if (self->actions_.onAudio) self->actions_.onAudio(); break;
        case IdCursor: if (self->actions_.onCursor) self->actions_.onCursor(); break;
        case IdMic: if (self->actions_.onMic) self->actions_.onMic(); break;
        case IdSettings: if (self->actions_.onSettings) self->actions_.onSettings(); break;
        case IdFolder: if (self->actions_.onFolder) self->actions_.onFolder(); break;
        default: break;
        }
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
