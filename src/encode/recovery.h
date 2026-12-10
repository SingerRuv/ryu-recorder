#pragma once
#include <string>

// Grabacion que quedo a medias (el programa murio durante la captura).
struct Orphan {
    std::wstring video;   // ...mp4.part.mkv
    std::wstring audio;   // ...mp4.part.pcm
    std::wstring mic;     // ...mp4.part.mic.pcm
    std::wstring format;  // ...mp4.part.fmt  ("44100 2" o "44100 2 48000 1")
    std::wstring target;  // ...recuperado.mp4
    unsigned long long bytes = 0;
};

bool FindOrphan(const std::wstring& dir, Orphan& out);
bool RecoverOrphan(const std::wstring& ffmpeg, const Orphan& orphan, std::wstring& error);
