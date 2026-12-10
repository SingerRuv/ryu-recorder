#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <mmdeviceapi.h>
#include <audioclient.h>

// Captura el audio del sistema (WASAPI loopback del dispositivo de salida).
class AudioCapture {
public:
    struct Device {
        std::wstring id;
        std::wstring name;
    };

    using Sink = std::function<bool(const uint8_t* data, size_t size)>;

    ~AudioCapture();

    static std::vector<Device> EnumerateDevices(bool loopback);

    // deviceId vacio = dispositivo predeterminado. loopback = audio del sistema,
    // si no, microfono.
    bool Init(const std::wstring& deviceId, bool loopback, std::wstring& error);
    int SampleRate() const { return sampleRate_; }
    int Channels() const { return channels_; }
    float Peak() const { return peak_.load(); }

    // Entrega PCM float32 entrelazado. En pausa descarta lo capturado sin emitirlo.
    void Run(std::atomic<bool>& running, std::atomic<bool>& paused, const Sink& sink);

private:
    IAudioClient* client_ = nullptr;
    IAudioCaptureClient* capture_ = nullptr;
    int sampleRate_ = 0;
    int channels_ = 0;
    bool isFloat_ = true;
    int bytesPerSample_ = 4;
    std::atomic<float> peak_{0.0f};
};
