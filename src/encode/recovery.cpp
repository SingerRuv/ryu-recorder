#include "recovery.h"

#include "ffmpeg_writer.h"
#include "mux.h"

#include <windows.h>
#include <cstdio>

static bool FileExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool FindOrphan(const std::wstring& dir, Orphan& out) {
    WIN32_FIND_DATAW data = {};
    const std::wstring pattern = dir + L"\\*.part.mkv";
    HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return false;

    out.video = dir + L"\\" + data.cFileName;
    ULARGE_INTEGER size = {};
    size.LowPart = data.nFileSizeLow;
    size.HighPart = data.nFileSizeHigh;
    out.bytes = size.QuadPart;
    FindClose(find);

    std::wstring base = out.video;
    const std::wstring suffix = L".part.mkv";
    if (base.size() > suffix.size()) base.resize(base.size() - suffix.size());

    out.audio = base + L".part.pcm";
    out.mic = base + L".part.mic.pcm";
    out.format = base + L".part.fmt";
    out.target = base + L"_recuperado.mp4";

    // Un .mkv vacio no se puede rescatar: se limpia para no preguntar en vano.
    if (out.bytes == 0) {
        DeleteFileW(out.video.c_str());
        DeleteFileW(out.audio.c_str());
        DeleteFileW(out.mic.c_str());
        DeleteFileW(out.format.c_str());
        return false;
    }
    return true;
}

bool RecoverOrphan(const std::wstring& ffmpeg, const Orphan& orphan, std::wstring& error) {
    if (!FileExists(orphan.video)) {
        error = L"Ya no existe el archivo a recuperar.";
        return false;
    }

    int sampleRate = 0;
    int channels = 0;
    int micRate = 0;
    int micChannels = 0;
    FILE* fmt = nullptr;
    _wfopen_s(&fmt, orphan.format.c_str(), L"r");
    if (fmt) {
        const int read = fscanf_s(fmt, "%d %d %d %d", &sampleRate, &channels, &micRate,
                                  &micChannels);
        if (read < 2) {
            sampleRate = 0;
            channels = 0;
        }
        if (read < 4) {
            micRate = 0;
            micChannels = 0;
        }
        fclose(fmt);
    }

    std::vector<MuxTrack> tracks;
    if (sampleRate > 0 && channels > 0 && FileExists(orphan.audio)) {
        tracks.push_back({ orphan.audio, sampleRate, channels });
    }
    if (micRate > 0 && micChannels > 0 && FileExists(orphan.mic)) {
        tracks.push_back({ orphan.mic, micRate, micChannels });
    }
    const std::wstring command2 = BuildMuxCommand(ffmpeg, orphan.video, tracks, orphan.target);

    int exitCode = 1;
    if (!FfmpegWriter::Run(command2, exitCode) || exitCode != 0) {
        error = L"ffmpeg no pudo reconstruir el archivo.";
        return false;
    }

    DeleteFileW(orphan.video.c_str());
    DeleteFileW(orphan.audio.c_str());
    DeleteFileW(orphan.mic.c_str());
    DeleteFileW(orphan.format.c_str());
    return true;
}
