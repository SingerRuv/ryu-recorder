#include "recorder.h"

#include "encode/mux.h"

#include <cstring>

namespace {

bool HasContent(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return false;
    return data.nFileSizeHigh > 0 || data.nFileSizeLow > 0;
}

}  // namespace

bool Recorder::Start(const Config& config, std::wstring& error) {
    if (running_) return false;

    ffmpeg_ = config.ffmpeg;
    output_ = config.output;
    tempVideo_ = output_ + L".part.mkv";
    tempAudio_ = output_ + L".part.pcm";
    tempMic_ = output_ + L".part.mic.pcm";
    tempFormat_ = output_ + L".part.fmt";

    if (config.useWindow) {
        useWindow_ = true;
        if (!window_.Init(config.window, error)) return false;
    } else {
        useWindow_ = false;
        if (!screen_.Init(config.monitor, error)) return false;
        screen_.SetRegion(config.regionX, config.regionY, config.regionW, config.regionH);
        // Sin exclusion disponible el marco quedaria dentro del video: se recorta
        // el margen para dejarlo fuera.
        if (config.insetCapture) {
            screen_.SetRegion(6, 6, screen_.Width() - 12, screen_.Height() - 12);
        }
    }
    width_ = useWindow_ ? window_.Width() : screen_.Width();
    height_ = useWindow_ ? window_.Height() : screen_.Height();

    overlays_.clear();
    overlayWarning_.clear();
    auto addWarning = [this](const std::wstring& text) {
        if (text.empty()) return;
        if (!overlayWarning_.empty()) overlayWarning_ += L"\n";
        overlayWarning_ += text;
    };

    if (config.camera) {
        auto overlay = std::make_unique<Overlay>();
        overlay->camera = true;
        overlay->x = config.cameraX;
        overlay->y = config.cameraY;
        overlay->side = config.cameraSide;
        std::wstring cameraError;
        if (overlay->cam.Init(config.cameraDevice, cameraError)) {
            overlays_.push_back(std::move(overlay));
        } else {
            addWarning(cameraError.empty() ? L"No se pudo iniciar la camara." : cameraError);
        }
    }

    if (config.overlayWindow) {
        if (!config.overlayHwnd) {
            addWarning(L"No encuentro la ventana superpuesta.");
        } else if (config.overlayHwnd != config.window) {
            auto overlay = std::make_unique<Overlay>();
            overlay->camera = false;
            overlay->x = config.overlayX;
            overlay->y = config.overlayY;
            overlay->side = config.overlaySide;
            std::wstring windowError;
            if (overlay->window.Init(config.overlayHwnd, windowError)) {
                overlays_.push_back(std::move(overlay));
            } else if (!windowError.empty()) {
                addWarning(windowError);
            }
        }
    }

    withAudio_ = config.audio;
    withMic_ = config.mic;
    sampleRate_ = 0;
    channels_ = 0;
    micSampleRate_ = 0;
    micChannels_ = 0;
    if (withAudio_) {
        if (!audio_.Init(config.audioDevice, true, error)) {
            withAudio_ = false;
        } else {
            sampleRate_ = audio_.SampleRate();
            channels_ = audio_.Channels();
        }
    }
    if (withMic_) {
        if (!mic_.Init(config.micDevice, false, error)) {
            withMic_ = false;
        } else {
            micSampleRate_ = mic_.SampleRate();
            micChannels_ = mic_.Channels();
        }
    }

    if (!writer_.StartVideo(config.ffmpeg, width_, height_, config.fps,
                            useWindow_ ? window_.PixelFormat() : screen_.PixelFormat(),
                            config.encoderArgs, tempVideo_, error)) {
        return false;
    }

    audioFile_ = nullptr;
    micFile_ = nullptr;
    if (withAudio_) {
        _wfopen_s(&audioFile_, tempAudio_.c_str(), L"wb");
        if (!audioFile_) {
            withAudio_ = false;
        }
    }
    if (withMic_) {
        _wfopen_s(&micFile_, tempMic_.c_str(), L"wb");
        if (!micFile_) {
            withMic_ = false;
        }
    }
    if (withAudio_ || withMic_) {
        FILE* fmt = nullptr;
        _wfopen_s(&fmt, tempFormat_.c_str(), L"w");
        if (fmt) {
            // Formato nuevo: sistema y micro. Antiguo: solo sistema.
            if (withMic_) {
                fprintf(fmt, "%d %d %d %d", sampleRate_, channels_, micSampleRate_, micChannels_);
            } else {
                fprintf(fmt, "%d %d", sampleRate_, channels_);
            }
            fclose(fmt);
        }
    }

    paused_ = false;
    running_ = true;
    sessionActive_ = true;
    encoderFailed_ = false;
    partial_ = false;

    ScreenCapture* screen = &screen_;
    WindowCapture* window = &window_;
    FfmpegWriter* writer = &writer_;
    const int fps = config.fps;
    const bool cursor = config.cursor;
    const bool useWindow = useWindow_;
    const bool swapRedBlue =
        !useWindow_ && std::strcmp(screen_.PixelFormat(), "rgba") == 0;
    videoThread_ = std::thread([screen, window, writer, this, fps, cursor, useWindow,
                                swapRedBlue] {
        auto emit = [this, writer, swapRedBlue](uint8_t* data, size_t size) {
            if (!overlays_.empty() && width_ > 0 && height_ > 0 &&
                size >= static_cast<size_t>(width_) * height_ * 4) {
                for (auto& overlay : overlays_) {
                    DrawOverlay(data, width_, height_, overlay->frame, overlay->x,
                                overlay->y, overlay->side, overlay->camera, swapRedBlue);
                }
            }
            if (writer->WriteVideo(data, size)) return true;
            // ffmpeg murio o dejo de aceptar datos: se corta tambien el audio.
            encoderFailed_ = true;
            running_ = false;
            if (onEncoderFailed_) onEncoderFailed_();
            return false;
        };
        if (useWindow) {
            window->Run(running_, paused_, fps, emit);
        } else {
            screen->Run(running_, paused_, fps, cursor, emit);
        }
    });

    for (auto& overlay : overlays_) {
        Overlay* source = overlay.get();
        overlay->thread = std::thread([this, source, fps] {
            if (source->camera) {
                source->cam.Run(source->run, [source](const uint8_t* data, int width,
                                                      int height) {
                    source->frame.StoreSquare(data, width, height, 384);
                });
            } else {
                WindowCapture* window = &source->window;
                source->window.Run(source->run, paused_, fps,
                                   [source, window](uint8_t* data, size_t) {
                                       source->frame.StoreSquare(data, window->Width(),
                                                                 window->Height(), 384);
                                       return true;
                                   });
            }
        });
    }

    if (withAudio_) {
        AudioCapture* capture = &audio_;
        FILE* file = audioFile_;
        audioThread_ = std::thread([capture, file, this] {
            capture->Run(running_, paused_, [file](const uint8_t* data, size_t size) {
                return file && fwrite(data, 1, size, file) == size;
            });
        });
    }

    if (withMic_) {
        AudioCapture* capture = &mic_;
        FILE* file = micFile_;
        micThread_ = std::thread([capture, file, this] {
            capture->Run(running_, paused_, [file](const uint8_t* data, size_t size) {
                return file && fwrite(data, 1, size, file) == size;
            });
        });
    }

    return true;
}

void Recorder::Pause() {
    if (running_) paused_ = true;
}

void Recorder::Resume() {
    if (running_) paused_ = false;
}

void Recorder::StopAsync(std::function<void(bool, const std::wstring&)> done) {
    if (!sessionActive_) return;
    sessionActive_ = false;
    running_ = false;

    std::thread([this, done] {
        if (videoThread_.joinable()) videoThread_.join();
        for (auto& overlay : overlays_) {
            overlay->run = false;
            if (overlay->thread.joinable()) overlay->thread.join();
        }
        overlays_.clear();
        if (audioThread_.joinable()) audioThread_.join();
        if (micThread_.joinable()) micThread_.join();

        int code = 0;
        const bool encoderOk = writer_.FinishVideo(code);
        if (audioFile_) {
            fclose(audioFile_);
            audioFile_ = nullptr;
        }
        if (micFile_) {
            fclose(micFile_);
            micFile_ = nullptr;
        }
        if (encoderOk) _wremove(L"ryu_ffmpeg.log");

        // Aunque el codificador haya fallado, si hay video en disco se intenta
        // montar: mas vale un MP4 corto que perder la grabacion entera.
        bool ok = false;
        const bool hasVideo = HasContent(tempVideo_);
        if (hasVideo) {
            std::vector<MuxTrack> tracks;
            if (withAudio_) tracks.push_back({ tempAudio_, sampleRate_, channels_ });
            if (withMic_) tracks.push_back({ tempMic_, micSampleRate_, micChannels_ });

            const std::wstring mux = BuildMuxCommand(ffmpeg_, tempVideo_, tracks, output_);

            int muxCode = 1;
            if (FfmpegWriter::Run(mux, muxCode) && muxCode == 0) {
                ok = true;
                _wremove(L"ryu_ffmpeg.log");
                _wremove(tempVideo_.c_str());
                _wremove(tempAudio_.c_str());
                _wremove(tempMic_.c_str());
                _wremove(tempFormat_.c_str());
            }
        }

        partial_ = ok && !encoderOk;
        if (!ok && !hasVideo) {
            // No hay nada que rescatar: no dejar restos que confundan al reabrir.
            _wremove(tempVideo_.c_str());
            _wremove(tempAudio_.c_str());
            _wremove(tempMic_.c_str());
            _wremove(tempFormat_.c_str());
        }
        if (done) done(ok, output_);
    }).detach();
}
