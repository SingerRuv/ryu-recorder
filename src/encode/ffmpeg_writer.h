#pragma once
#include <windows.h>
#include <cstdint>
#include <string>

// Controla el proceso ffmpeg que codifica el video.
class FfmpegWriter {
public:
    ~FfmpegWriter();

    static std::wstring FindFfmpeg();
    static bool HasQsv(const std::wstring& ffmpeg);
    static bool Run(const std::wstring& commandLine, int& exitCode, DWORD timeoutMs = INFINITE);

    bool StartVideo(const std::wstring& ffmpeg, int width, int height, int fps,
                    const char* pixelFormat, const std::wstring& encoderArgs,
                    const std::wstring& output, std::wstring& error);
    bool WriteVideo(const uint8_t* data, size_t size);
    bool FinishVideo(int& exitCode);

private:
    HANDLE process_ = nullptr;
    HANDLE stdinWrite_ = nullptr;
};
