#pragma once
#include <string>
#include <vector>

// Una pista de audio ya capturada a fichero (float32 entrelazado).
struct MuxTrack {
    std::wstring path;
    int sampleRate = 0;
    int channels = 0;
};

// Comando ffmpeg que copia el video tal cual y monta las pistas de audio.
// La primera pista queda como predeterminada cuando hay varias.
std::wstring BuildMuxCommand(const std::wstring& ffmpeg, const std::wstring& video,
                             const std::vector<MuxTrack>& tracks, const std::wstring& output);
