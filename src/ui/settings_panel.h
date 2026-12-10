#pragma once
#include <windows.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gfx.h"

// Panel de ajustes: pantallas con miniatura, fps, calidad e indicador.
class SettingsPanel {
public:
    struct Card {
        int index = 0;
        std::wstring title;
        std::wstring subtitle;
        bool primary = false;
        bool selected = false;
        int thumbWidth = 0;
        int thumbHeight = 0;
        std::vector<uint8_t> thumbBgra;
        std::shared_ptr<Gdiplus::Bitmap> thumb;
    };

    struct Actions {
        std::function<void(int)> onMonitor;
        std::function<void(int)> onFps;
        std::function<void(int)> onQuality;
        std::function<void(bool)> onIndicator;
        std::function<void()> onRefresh;
        std::function<void()> onFolder;
        std::function<void()> onAudio;
        std::function<void()> onMic;
        std::function<void(int)> onSource;
        std::function<void()> onWindow;
        std::function<void()> onAdvanced;
    };

    bool Create(HINSTANCE instance, const Actions& actions);
    void Destroy();
    void Open(POINT anchor, std::vector<Card> cards, int fps, int quality, bool indicator,
              const std::wstring& folder, const std::wstring& audio, const std::wstring& mic,
              bool windowMode, const std::wstring& windowTitle);
    void Update(std::vector<Card> cards, int fps, int quality, bool indicator,
                const std::wstring& folder, const std::wstring& audio, const std::wstring& mic,
                bool windowMode, const std::wstring& windowTitle);
    void Close();
    bool IsOpen() const;
    HWND Hwnd() const { return hwnd_; }

private:
    enum class Target { None, Card, Fps, Quality, Indicator, Refresh, Folder, Audio, Mic, Source, Window, Advanced };

    struct Hit {
        Target target = Target::None;
        int value = 0;
    };

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static SettingsPanel* Self();

    void Rebuild();
    void Paint();
    Hit HitTest(POINT point) const;

    HWND hwnd_ = nullptr;
    Actions actions_;
    std::vector<Card> cards_;
    int fps_ = 30;
    int quality_ = 1;
    bool indicator_ = true;
    bool windowMode_ = false;
    std::wstring windowTitle_;
    std::wstring folder_;
    std::wstring audio_;
    std::wstring mic_;
    int width_ = 440;
    int height_ = 300;
    int columns_ = 2;

    std::vector<RECT> cardRects_;
    std::vector<RECT> sourceRects_;
    std::vector<RECT> fpsRects_;
    std::vector<RECT> qualityRects_;
    std::vector<RECT> indicatorRects_;
    RECT refreshRect_ = {};
    RECT folderRect_ = {};
    RECT audioRect_ = {};
    RECT micRect_ = {};
    RECT windowRect_ = {};
    RECT advancedRect_ = {};

    gfx::Surface surface_;
    Gdiplus::FontFamily* family_ = nullptr;
    Gdiplus::Font* font_ = nullptr;
    Gdiplus::Font* fontSmall_ = nullptr;
    Gdiplus::Font* fontTitle_ = nullptr;
};
