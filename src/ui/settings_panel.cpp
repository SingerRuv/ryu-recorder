#include "settings_panel.h"

#include <windowsx.h>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

using namespace Gdiplus;

namespace {

const unsigned kPanelBg = 0x1A1D24;
const unsigned kCardBg = 0x232833;
const unsigned kCardSel = 0x2A3446;
const unsigned kPillBg = 0x2E323C;
const unsigned kAccent = 0x4DA3FF;
const unsigned kText = 0xE6E6E6;
const unsigned kTextDim = 0x8A909C;
const int kPadding = 16;
const int kCardHeight = 132;
const int kCardGap = 10;

SettingsPanel* g_panel = nullptr;

void DrawPill(Graphics& g, const RECT& r, const std::wstring& text, bool selected,
              const Font& font) {
    const RectF rf(static_cast<float>(r.left), static_cast<float>(r.top),
                   static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top));
    gfx::FillRound(g, rf, 13.0f, gfx::Hex(selected ? kAccent : kPillBg));
    gfx::DrawLabel(g, text, rf, font, gfx::Hex(selected ? 0xFFFFFF : 0xC8CDD6),
                   StringAlignmentCenter);
}

void DrawCard(Graphics& g, const RECT& r, const SettingsPanel::Card& card, const Font& title,
              const Font& smallFont) {
    const RectF rf(static_cast<float>(r.left), static_cast<float>(r.top),
                   static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top));
    gfx::FillRound(g, rf, 10.0f, gfx::Hex(card.selected ? kCardSel : kCardBg));
    if (card.selected) {
        gfx::StrokeRound(g, RectF(rf.X + 0.75f, rf.Y + 0.75f, rf.Width - 1.5f, rf.Height - 1.5f),
                         10.0f, 1.5f, gfx::Hex(kAccent));
    }

    const RectF thumb(rf.X + 8, rf.Y + 8, rf.Width - 16, 82);
    gfx::FillRound(g, thumb, 6.0f, gfx::Hex(0x14171D));

    if (card.thumb && card.thumbWidth > 0 && card.thumbHeight > 0) {
        const float scaleX = thumb.Width / static_cast<float>(card.thumbWidth);
        const float scaleY = thumb.Height / static_cast<float>(card.thumbHeight);
        const float scale = scaleX < scaleY ? scaleX : scaleY;
        const float w = card.thumbWidth * scale;
        const float h = card.thumbHeight * scale;
        const RectF dest(thumb.X + (thumb.Width - w) / 2.0f, thumb.Y + (thumb.Height - h) / 2.0f,
                         w, h);
        g.DrawImage(card.thumb.get(), dest);
    }

    gfx::DrawLabel(g, card.title, RectF(rf.X + 10, rf.Y + 92, rf.Width - 20, 18), title,
                   gfx::Hex(kText), StringAlignmentNear);
    gfx::DrawLabel(g, card.subtitle, RectF(rf.X + 10, rf.Y + 110, rf.Width - 20, 16), smallFont,
                   gfx::Hex(kTextDim), StringAlignmentNear);
}

}  // namespace

SettingsPanel* SettingsPanel::Self() { return g_panel; }

bool SettingsPanel::Create(HINSTANCE instance, const Actions& actions) {
    actions_ = actions;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SettingsPanel::WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"RyuSettingsWnd";
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                            L"RyuSettingsWnd", L"Ajustes", WS_POPUP,
                            0, 0, 10, 10, nullptr, nullptr, instance, nullptr);
    if (!hwnd_) return false;

    SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE);

    family_ = new FontFamily(L"Segoe UI");
    font_ = new Font(family_, 14.0f, FontStyleRegular, UnitPixel);
    fontSmall_ = new Font(family_, 12.0f, FontStyleRegular, UnitPixel);
    fontTitle_ = new Font(family_, 14.0f, FontStyleBold, UnitPixel);

    g_panel = this;
    return true;
}

void SettingsPanel::Destroy() {
    g_panel = nullptr;
    cards_.clear();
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

bool SettingsPanel::IsOpen() const {
    return hwnd_ && IsWindowVisible(hwnd_);
}

void SettingsPanel::Update(std::vector<Card> cards, int fps, int quality, bool indicator,
                           const std::wstring& folder, const std::wstring& audio,
                           const std::wstring& mic, bool windowMode,
                           const std::wstring& windowTitle) {
    cards_.clear();
    cards_ = std::move(cards);
    fps_ = fps;
    quality_ = quality;
    indicator_ = indicator;
    folder_ = folder;
    audio_ = audio;
    mic_ = mic;
    windowMode_ = windowMode;
    windowTitle_ = windowTitle;

    for (auto& card : cards_) {
        if (card.thumbWidth > 0 && card.thumbHeight > 0 && !card.thumbBgra.empty()) {
            card.thumb = std::make_shared<Bitmap>(card.thumbWidth, card.thumbHeight,
                                                  card.thumbWidth * 4, PixelFormat32bppRGB,
                                                  card.thumbBgra.data());
        }
    }
    Rebuild();
    if (IsOpen()) Paint();
}

void SettingsPanel::Open(POINT anchor, std::vector<Card> cards, int fps, int quality,
                         bool indicator, const std::wstring& folder, const std::wstring& audio,
                         const std::wstring& mic, bool windowMode,
                         const std::wstring& windowTitle) {
    if (!hwnd_) return;
    Update(std::move(cards), fps, quality, indicator, folder, audio, mic, windowMode, windowTitle);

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

void SettingsPanel::Close() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void SettingsPanel::Rebuild() {
    cardRects_.clear();
    sourceRects_.clear();

    int y = 46;
    sourceRects_.push_back({ 112, y, 202, y + 28 });
    sourceRects_.push_back({ 210, y, 300, y + 28 });
    y += 38;

    columns_ = cards_.size() <= 1 ? 1 : 2;
    const int inner = width_ - kPadding * 2;
    const int cardWidth = columns_ == 1 ? inner : (inner - kCardGap) / 2;
    const int rows = columns_ == 1 ? static_cast<int>(cards_.size())
                                   : static_cast<int>((cards_.size() + 1) / 2);

    if (windowMode_) {
        windowRect_ = { 112, y, width_ - kPadding, y + 28 };
        y += 38;
    } else {
        for (size_t i = 0; i < cards_.size(); ++i) {
            const int row = static_cast<int>(i) / columns_;
            const int col = static_cast<int>(i) % columns_;
            RECT r = { kPadding + col * (cardWidth + kCardGap),
                       y + row * (kCardHeight + kCardGap),
                       kPadding + col * (cardWidth + kCardGap) + cardWidth,
                       y + row * (kCardHeight + kCardGap) + kCardHeight };
            cardRects_.push_back(r);
        }
        if (rows > 0) y += rows * kCardHeight + (rows - 1) * kCardGap + 14;
    }

    auto row = [&](int count, int pillWidth) {
        std::vector<RECT> rects;
        for (int i = 0; i < count; ++i) {
            RECT r = { 112 + i * (pillWidth + 8), y, 112 + i * (pillWidth + 8) + pillWidth, y + 28 };
            rects.push_back(r);
        }
        y += 38;
        return rects;
    };

    fpsRects_ = row(2, 54);
    qualityRects_ = row(3, 70);
    indicatorRects_ = row(2, 54);

    folderRect_ = { 112, y, width_ - kPadding, y + 28 };
    y += 38;

    audioRect_ = { 112, y, width_ - kPadding, y + 28 };
    y += 38;

    micRect_ = { 112, y, width_ - kPadding, y + 28 };
    y += 38;

    advancedRect_ = { kPadding, y, width_ - kPadding, y + 30 };
    y += 40;

    height_ = y + 10;
    refreshRect_ = { width_ - kPadding - 92, 12, width_ - kPadding, 38 };

    // Solo se recrea la superficie cuando cambia el tamano.
    if (!surface_.canvas || surface_.width != width_ || surface_.height != height_) {
        surface_.Destroy();
        surface_.Create(width_, height_);
        if (hwnd_) {
            SetWindowPos(hwnd_, nullptr, 0, 0, width_, height_,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

void SettingsPanel::Paint() {
    if (!surface_.canvas) return;
    Graphics& g = *surface_.canvas;
    g.Clear(Color(0, 0, 0, 0));

    gfx::FillRound(g, RectF(0, 0, static_cast<float>(width_), static_cast<float>(height_)),
                   14.0f, gfx::Hex(kPanelBg));
    gfx::StrokeRound(g, RectF(0.5f, 0.5f, width_ - 1.0f, height_ - 1.0f), 14.0f, 1.0f,
                     gfx::Hex(0x2A2E37));

    gfx::DrawLabel(g, L"Fuente", RectF(kPadding, 12, 120, 26), *fontTitle_,
                   gfx::Hex(kText), StringAlignmentNear);

    const RectF refresh(static_cast<float>(refreshRect_.left),
                        static_cast<float>(refreshRect_.top),
                        static_cast<float>(refreshRect_.right - refreshRect_.left),
                        static_cast<float>(refreshRect_.bottom - refreshRect_.top));
    gfx::FillRound(g, refresh, 8.0f, gfx::Hex(kPillBg));
    gfx::DrawLabel(g, L"Actualizar", refresh, *fontSmall_, gfx::Hex(0xC8CDD6),
                   StringAlignmentCenter);

    auto label = [&](const wchar_t* text, int yy) {
        gfx::DrawLabel(g, text, RectF(kPadding, static_cast<float>(yy) - 6, 90, 38), *font_,
                       gfx::Hex(kTextDim), StringAlignmentNear);
    };

    label(L"Fuente", sourceRects_[0].top);
    DrawPill(g, sourceRects_[0], L"Pantalla", !windowMode_, *font_);
    DrawPill(g, sourceRects_[1], L"Ventana", windowMode_, *font_);

    if (windowMode_) {
        label(L"Ventana", windowRect_.top);
        const RectF box(static_cast<float>(windowRect_.left),
                        static_cast<float>(windowRect_.top),
                        static_cast<float>(windowRect_.right - windowRect_.left),
                        static_cast<float>(windowRect_.bottom - windowRect_.top));
        gfx::FillRound(g, box, 13.0f, gfx::Hex(kPillBg));
        const std::wstring text = windowTitle_.empty() ? L"Elige una ventana" : windowTitle_;
        gfx::DrawLabel(g, text, RectF(box.X + 12, box.Y, box.Width - 24, box.Height),
                       *fontSmall_, gfx::Hex(0xC8CDD6), StringAlignmentNear);
    } else {
        for (size_t i = 0; i < cards_.size() && i < cardRects_.size(); ++i) {
            DrawCard(g, cardRects_[i], cards_[i], *font_, *fontSmall_);
        }
    }

    const int fpsY = fpsRects_.empty() ? 0 : fpsRects_[0].top;
    label(L"Fps", fpsY);
    DrawPill(g, fpsRects_[0], L"30", fps_ == 30, *font_);
    DrawPill(g, fpsRects_[1], L"60", fps_ == 60, *font_);

    const int qualityY = qualityRects_.empty() ? 0 : qualityRects_[0].top;
    label(L"Calidad", qualityY);
    DrawPill(g, qualityRects_[0], L"Baja", quality_ == 0, *font_);
    DrawPill(g, qualityRects_[1], L"Media", quality_ == 1, *font_);
    DrawPill(g, qualityRects_[2], L"Alta", quality_ == 2, *font_);

    const int indicatorY = indicatorRects_.empty() ? 0 : indicatorRects_[0].top;
    label(L"Indicador", indicatorY);
    DrawPill(g, indicatorRects_[0], L"Si", indicator_, *font_);
    DrawPill(g, indicatorRects_[1], L"No", !indicator_, *font_);

    const int folderY = folderRect_.top;
    label(L"Carpeta", folderY);
    const RectF folderBox(static_cast<float>(folderRect_.left),
                          static_cast<float>(folderRect_.top),
                          static_cast<float>(folderRect_.right - folderRect_.left),
                          static_cast<float>(folderRect_.bottom - folderRect_.top));
    gfx::FillRound(g, folderBox, 13.0f, gfx::Hex(kPillBg));
    gfx::DrawLabel(g, folder_,
                   RectF(folderBox.X + 12, folderBox.Y, folderBox.Width - 24, folderBox.Height),
                   *fontSmall_, gfx::Hex(0xC8CDD6), StringAlignmentNear);

    const int audioY = audioRect_.top;
    label(L"Audio", audioY);
    const RectF audioBox(static_cast<float>(audioRect_.left),
                         static_cast<float>(audioRect_.top),
                         static_cast<float>(audioRect_.right - audioRect_.left),
                         static_cast<float>(audioRect_.bottom - audioRect_.top));
    gfx::FillRound(g, audioBox, 13.0f, gfx::Hex(kPillBg));
    gfx::DrawLabel(g, audio_,
                   RectF(audioBox.X + 12, audioBox.Y, audioBox.Width - 24, audioBox.Height),
                   *fontSmall_, gfx::Hex(0xC8CDD6), StringAlignmentNear);

    const int micY = micRect_.top;
    label(L"Micrófono", micY);
    const RectF micBox(static_cast<float>(micRect_.left),
                       static_cast<float>(micRect_.top),
                       static_cast<float>(micRect_.right - micRect_.left),
                       static_cast<float>(micRect_.bottom - micRect_.top));
    gfx::FillRound(g, micBox, 13.0f, gfx::Hex(kPillBg));
    gfx::DrawLabel(g, mic_,
                   RectF(micBox.X + 12, micBox.Y, micBox.Width - 24, micBox.Height),
                   *fontSmall_, gfx::Hex(0xC8CDD6), StringAlignmentNear);

    const RectF advanced(static_cast<float>(advancedRect_.left),
                         static_cast<float>(advancedRect_.top),
                         static_cast<float>(advancedRect_.right - advancedRect_.left),
                         static_cast<float>(advancedRect_.bottom - advancedRect_.top));
    gfx::FillRound(g, advanced, 10.0f, gfx::Hex(kPillBg));
    gfx::DrawLabel(g, L"Modo avanzado\u2026", advanced, *font_, gfx::Hex(0xC8CDD6),
                   StringAlignmentCenter);

    surface_.Push(hwnd_);
}

SettingsPanel::Hit SettingsPanel::HitTest(POINT point) const {
    auto inside = [&](const RECT& r) {
        return point.x >= r.left && point.x <= r.right && point.y >= r.top && point.y <= r.bottom;
    };

    for (size_t i = 0; i < sourceRects_.size(); ++i) {
        if (inside(sourceRects_[i])) return { Target::Source, static_cast<int>(i) };
    }
    if (windowMode_ && inside(windowRect_)) return { Target::Window, 0 };
    for (size_t i = 0; i < cardRects_.size(); ++i) {
        if (inside(cardRects_[i])) return { Target::Card, static_cast<int>(i) };
    }
    for (size_t i = 0; i < fpsRects_.size(); ++i) {
        if (inside(fpsRects_[i])) return { Target::Fps, i == 1 ? 60 : 30 };
    }
    for (size_t i = 0; i < qualityRects_.size(); ++i) {
        if (inside(qualityRects_[i])) return { Target::Quality, static_cast<int>(i) };
    }
    for (size_t i = 0; i < indicatorRects_.size(); ++i) {
        if (inside(indicatorRects_[i])) return { Target::Indicator, i == 0 ? 1 : 0 };
    }
    if (inside(refreshRect_)) return { Target::Refresh, 0 };
    if (inside(folderRect_)) return { Target::Folder, 0 };
    if (inside(audioRect_)) return { Target::Audio, 0 };
    if (inside(micRect_)) return { Target::Mic, 0 };
    if (inside(advancedRect_)) return { Target::Advanced, 0 };
    return {};
}

LRESULT CALLBACK SettingsPanel::WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsPanel* self = Self();
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) self->Close();
        return 0;

    case WM_LBUTTONUP: {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        const Hit hit = self->HitTest(pt);
        switch (hit.target) {
        case Target::Card:
            if (hit.value >= 0 && hit.value < static_cast<int>(self->cards_.size())) {
                if (self->actions_.onMonitor) {
                    self->actions_.onMonitor(self->cards_[hit.value].index);
                }
            }
            break;
        case Target::Fps:
            if (self->actions_.onFps) self->actions_.onFps(hit.value);
            break;
        case Target::Quality:
            if (self->actions_.onQuality) self->actions_.onQuality(hit.value);
            break;
        case Target::Indicator:
            if (self->actions_.onIndicator) self->actions_.onIndicator(hit.value != 0);
            break;
        case Target::Refresh:
            if (self->actions_.onRefresh) self->actions_.onRefresh();
            break;
        case Target::Folder:
            if (self->actions_.onFolder) self->actions_.onFolder();
            break;
        case Target::Audio:
            if (self->actions_.onAudio) self->actions_.onAudio();
            break;
        case Target::Mic:
            if (self->actions_.onMic) self->actions_.onMic();
            break;
        case Target::Source:
            if (self->actions_.onSource) self->actions_.onSource(hit.value);
            break;
        case Target::Window:
            if (self->actions_.onWindow) self->actions_.onWindow();
            break;
        case Target::Advanced:
            if (self->actions_.onAdvanced) self->actions_.onAdvanced();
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
