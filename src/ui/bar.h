#pragma once
#include <windows.h>
#include <functional>
#include <string>

#include "gfx.h"

// Dock flotante con los controles de grabacion.
class Bar {
public:
    enum class State { Idle, Recording, Paused };

    struct Actions {
        std::function<void()> onRecord;
        std::function<void()> onPause;
        std::function<void()> onRegion;
        std::function<void()> onAudio;
        std::function<void()> onCursor;
        std::function<void()> onMic;
        std::function<void()> onSettings;
        std::function<void()> onFolder;
        std::function<void()> onMenu;
        std::function<void(int, int)> onMoved;
    };

    bool Create(HINSTANCE instance, const Actions& actions, int x, int y);
    void Destroy();

    bool Excluded() const { return excluded_; }
    HWND Hwnd() const { return hwnd_; }
    void SetState(State state, bool audio, bool cursor, bool mic, bool hasRegion);
    void SetTimerText(const std::wstring& text);
    void SetHint(const std::wstring& text);
    void Show(bool show);
    RECT WindowRect() const;

private:
    enum Id { IdNone = -1, IdRecord, IdPause, IdRegion, IdAudio, IdCursor, IdMic, IdSettings, IdFolder, IdBackground, IdCount };

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static Bar* Self();

    void Layout();
    void Paint();
    int HitTest(POINT point) const;
    void DrawIcon(int id, Gdiplus::Graphics& graphics, const Gdiplus::RectF& box) const;

    HWND hwnd_ = nullptr;
    Actions actions_;
    State state_ = State::Idle;
    bool audio_ = true;
    bool cursorOn_ = true;
    bool mic_ = false;
    bool hasRegion_ = false;
    bool excluded_ = false;
    std::wstring timerText_;
    std::wstring hint_ = L"Listo";
    int hover_ = IdNone;
    int pressed_ = IdNone;
    int dragOffsetX_ = 0;
    int dragOffsetY_ = 0;
    bool dragging_ = false;

    gfx::Surface surface_;
    Gdiplus::FontFamily* family_ = nullptr;
    Gdiplus::Font* font_ = nullptr;
    Gdiplus::Font* fontSmall_ = nullptr;
    Gdiplus::RectF bounds_[IdCount] = {};
};
