#pragma once
#include <windows.h>

// Marco de estado que se dibuja sobre el escritorio y queda excluido de la
// captura, de modo que nunca aparece en el video.
class Indicator {
public:
    enum class State { Stopped, Recording, Paused };

    bool Create(HINSTANCE instance);
    void Destroy();
    bool CanExclude() const { return excluded_; }
    void SetState(State state, const RECT& regionScreen);
    void Hide();

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    HWND hwnd_ = nullptr;
    State state_ = State::Stopped;
    RECT region_ = {};
    RECT ring_ = {};
    bool excluded_ = false;
    HFONT font_ = nullptr;
};
