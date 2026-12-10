#include "mux.h"

std::wstring BuildMuxCommand(const std::wstring& ffmpeg, const std::wstring& video,
                             const std::vector<MuxTrack>& tracks, const std::wstring& output) {
    std::wstring command = L"\"" + ffmpeg + L"\" -hide_banner -loglevel error -y"
                           L" -i \"" + video + L"\"";

    std::wstring maps = L" -map 0:v:0";
    int input = 1;
    for (const auto& track : tracks) {
        command += L" -f f32le -ar " + std::to_wstring(track.sampleRate) +
                   L" -ac " + std::to_wstring(track.channels) + L" -i \"" + track.path + L"\"";
        maps += L" -map " + std::to_wstring(input++) + L":a:0";
    }

    command += maps + L" -c:v copy";
    if (tracks.empty()) {
        command += L" -an";
    } else {
        command += L" -c:a aac -b:a 160k -shortest";
        if (tracks.size() > 1) command += L" -disposition:a:0 default";
    }
    command += L" \"" + output + L"\"";
    return command;
}
