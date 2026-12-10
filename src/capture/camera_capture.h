#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct IMFSourceReader;

// Camara web via Media Foundation. Entrega BGRA top-down, ya recortado por el
// compositor.
class CameraCapture {
public:
    struct Device {
        std::wstring id;
        std::wstring name;
    };

    using Sink = std::function<void(const uint8_t* data, int width, int height)>;

    ~CameraCapture();

    static std::vector<Device> EnumerateDevices();

    // id vacio = primera camara disponible.
    bool Init(const std::wstring& deviceId, std::wstring& error);
    void Run(std::atomic<bool>& running, const Sink& sink);

private:
    void Destroy();

    IMFSourceReader* reader_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    int stride_ = 0;
    bool mfStarted_ = false;
};
