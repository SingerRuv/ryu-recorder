#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <d3d11.h>
#include <wrl/client.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <Windows.Graphics.Capture.Interop.h>

struct WindowInfo {
    HWND hwnd = nullptr;
    std::wstring title;
    std::wstring process;
};

// Captura una ventana concreta con Windows.Graphics.Capture.
// Incluye el cursor por si mismo (no hay que dibujarlo).
class WindowCapture {
public:
    using Sink = std::function<bool(const uint8_t* data, size_t size)>;

    static std::vector<WindowInfo> EnumerateWindows();

    bool Init(HWND target, std::wstring& error);
    int Width() const { return width_; }
    int Height() const { return height_; }
    const char* PixelFormat() const { return "bgra"; }
    HWND Target() const { return hwnd_; }
    RECT WindowScreenRect() const;

    void Run(std::atomic<bool>& running, std::atomic<bool>& paused, int fps, const Sink& sink);

private:
    bool CopyFrame(const Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IDirect3D11CaptureFrame>& frame);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice> rtDevice_;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem> item_;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IDirect3D11CaptureFramePool> pool_;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IGraphicsCaptureSession> session_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging_;

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    int frameWidth_ = 0;
    int frameHeight_ = 0;
    std::vector<uint8_t> canvas_;
};
