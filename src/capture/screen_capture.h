#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

// Captura del escritorio por DXGI Desktop Duplication (GPU).
class ScreenCapture {
public:
    using Sink = std::function<bool(const uint8_t* data, size_t size)>;

    static void EnumerateMonitorRects(std::vector<RECT>& rects);

    bool Init(int outputIndex, std::wstring& error);
    void SetRegion(int x, int y, int w, int h);  // relativo al monitor
    int Width() const { return outWidth_; }
    int Height() const { return outHeight_; }
    RECT RegionScreen() const;
    const char* PixelFormat() const { return pixelFormat_; }

    // Entrega frames a fps constantes hasta que running sea false o sink falle.
    // Mientras paused sea true no emite ni avanza el tiempo grabado.
    void Run(std::atomic<bool>& running, std::atomic<bool>& paused, int fps,
             bool drawCursor, const Sink& sink);

    // Un unico frame, para miniaturas del panel de ajustes.
    bool Snapshot(std::vector<uint8_t>& frame);
    bool AccessLost() const { return accessLost_; }

private:
    bool GrabFrame(std::vector<uint8_t>& out);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGIOutput1> output_;
    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> duplication_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging_;
    int monWidth_ = 0;
    int monHeight_ = 0;
    int originX_ = 0;
    int originY_ = 0;
    int regionX_ = 0;
    int regionY_ = 0;
    int regionW_ = 0;
    int regionH_ = 0;
    int outWidth_ = 0;
    int outHeight_ = 0;
    std::atomic<bool> accessLost_{false};
    const char* pixelFormat_ = "bgra";
};
