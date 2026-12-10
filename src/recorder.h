#pragma once
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>

#include "capture/screen_capture.h"
#include "capture/window_capture.h"
#include "capture/audio_capture.h"
#include "encode/ffmpeg_writer.h"

// Gestiona una sesion de grabacion completa: captura, codificacion y montaje.
class Recorder {
public:
    struct Config {
        std::wstring ffmpeg;
        std::wstring encoderArgs;
        int fps = 30;
        int monitor = 0;
        bool audio = true;
        bool cursor = true;
        std::wstring audioDevice;
        bool mic = false;
        std::wstring micDevice;
        bool useWindow = false;
        HWND window = nullptr;
        int regionX = 0;
        int regionY = 0;
        int regionW = 0;
        int regionH = 0;
        bool insetCapture = false;
        std::wstring output;
    };

    bool Start(const Config& config, std::wstring& error);
    void Pause();
    void Resume();
    bool Paused() const { return paused_; }
    RECT CaptureScreenRect() const {
        return useWindow_ ? window_.WindowScreenRect() : screen_.RegionScreen();
    }
    bool AccessLost() const { return screen_.AccessLost(); }
    bool WindowClosed() const {
        return useWindow_ && window_.Target() && !IsWindow(window_.Target());
    }
    bool EncoderFailed() const { return encoderFailed_; }
    bool Partial() const { return partial_; }
    bool HadAudio() const { return withAudio_; }
    float AudioPeak() const { return audio_.Peak(); }
    void SetOnEncoderFailed(std::function<void()> handler) { onEncoderFailed_ = std::move(handler); }
    void StopAsync(std::function<void(bool, const std::wstring&)> done);

private:
    ScreenCapture screen_;
    WindowCapture window_;
    bool useWindow_ = false;
    AudioCapture audio_;
    AudioCapture mic_;
    FfmpegWriter writer_;
    std::thread videoThread_;
    std::thread audioThread_;
    std::thread micThread_;
    FILE* audioFile_ = nullptr;
    FILE* micFile_ = nullptr;
    std::atomic<bool> running_{false};
    std::atomic<bool> paused_{false};
    std::atomic<bool> encoderFailed_{false};
    bool partial_ = false;
    bool sessionActive_ = false;
    std::function<void()> onEncoderFailed_;
    bool withAudio_ = false;
    bool withMic_ = false;
    int sampleRate_ = 0;
    int channels_ = 0;
    int micSampleRate_ = 0;
    int micChannels_ = 0;
    int width_ = 0;
    int height_ = 0;
    std::wstring ffmpeg_;
    std::wstring output_;
    std::wstring tempVideo_;
    std::wstring tempAudio_;
    std::wstring tempMic_;
    std::wstring tempFormat_;
};
