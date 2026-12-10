#pragma once
#include <windows.h>
#include <functional>
#include <string>

#include "gfx.h"

// Ventana "Modo avanzado": activa la camara y la ventana superpuesta, y abre el
// editor para colocarlas.
class SourcePicker {
public:
    struct Actions {
        std::function<void()> onCameraToggle;
        std::function<void()> onCameraDevice;
        std::function<void()> onWindowToggle;
        std::function<void()> onWindowPick;
        std::function<void()> onPlace;
    };

    bool Create(HINSTANCE instance, const Actions& actions);
    void Destroy();
    void Open(POINT anchor, const std::wstring& source, bool camera,
              const std::wstring& cameraName, bool overlayWindow,
              const std::wstring& windowName, bool recording);
    void Update(const std::wstring& source, bool camera, const std::wstring& cameraName,
                bool overlayWindow, const std::wstring& windowName, bool recording);
    void Close();
    bool IsOpen() const;
    HWND Hwnd() const { return hwnd_; }

private:
    enum class Target { None, Camera, CameraDevice, Window, WindowPick, Place, Close };

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static SourcePicker* Self();
    void Paint();
    Target HitTest(POINT point) const;

    HWND hwnd_ = nullptr;
    Actions actions_;
    bool camera_ = false;
    bool overlayWindow_ = false;
    bool recording_ = false;
    std::wstring source_;
    std::wstring cameraName_;
    std::wstring windowName_;
    int width_ = 520;
    int height_ = 296;

    RECT cameraRect_ = {};
    RECT cameraDeviceRect_ = {};
    RECT windowRect_ = {};
    RECT windowPickRect_ = {};
    RECT placeRect_ = {};
    RECT closeRect_ = {};

    gfx::Surface surface_;
    Gdiplus::FontFamily* family_ = nullptr;
    Gdiplus::Font* font_ = nullptr;
    Gdiplus::Font* fontSmall_ = nullptr;
    Gdiplus::Font* fontTitle_ = nullptr;
};
