#include "settings.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>

std::wstring ExeDir() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring full = path;
    const size_t pos = full.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : full.substr(0, pos);
}

std::wstring SettingsPath() {
    static std::wstring cached;
    if (!cached.empty()) return cached;

    const std::wstring besideExe = ExeDir() + L"\\RyuRecorder.ini";
    HANDLE file = CreateFileW(besideExe.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        CloseHandle(file);
        cached = besideExe;
        return cached;
    }

    wchar_t appData[MAX_PATH] = {};
    GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH);
    const std::wstring dir = std::wstring(appData) + L"\\RyuRecorder";
    CreateDirectoryW(dir.c_str(), nullptr);
    cached = dir + L"\\RyuRecorder.ini";
    return cached;
}

static int ReadInt(const wchar_t* key, int fallback) {
    return static_cast<int>(GetPrivateProfileIntW(L"ryu", key, fallback, SettingsPath().c_str()));
}

static std::wstring ReadString(const wchar_t* key) {
    wchar_t buffer[512] = {};
    GetPrivateProfileStringW(L"ryu", key, L"", buffer, 512, SettingsPath().c_str());
    return buffer;
}

static float ReadFloat(const wchar_t* key, float fallback) {
    wchar_t buffer[64] = {};
    GetPrivateProfileStringW(L"ryu", key, L"", buffer, 64, SettingsPath().c_str());
    wchar_t* end = nullptr;
    const float value = wcstof(buffer, &end);
    return end == buffer ? fallback : value;
}

Settings LoadSettings() {
    Settings s;
    s.monitor = ReadInt(L"monitor", 0);
    s.monitorDevice = ReadString(L"monitorDevice");
    s.outputDir = ReadString(L"outputDir");
    s.audioDevice = ReadString(L"audioDevice");
    s.mic = ReadInt(L"mic", 0) != 0;
    s.micDevice = ReadString(L"micDevice");
    s.windowCapture = ReadInt(L"windowCapture", 0) != 0;
    s.windowTitle = ReadString(L"windowTitle");
    s.camera = ReadInt(L"camera", 0) != 0;
    s.cameraDevice = ReadString(L"cameraDevice");
    s.cameraX = ReadFloat(L"cameraX", 0.72f);
    s.cameraY = ReadFloat(L"cameraY", 0.70f);
    s.cameraSide = ReadFloat(L"cameraSide", 0.25f);
    s.overlayWindow = ReadInt(L"overlayWindow", 0) != 0;
    s.overlayTitle = ReadString(L"overlayTitle");
    s.overlayX = ReadFloat(L"overlayX", 0.03f);
    s.overlayY = ReadFloat(L"overlayY", 0.70f);
    s.overlaySide = ReadFloat(L"overlaySide", 0.25f);
    auto clamp = [](float value, float minValue, float maxValue) {
        return value < minValue ? minValue : (value > maxValue ? maxValue : value);
    };
    s.cameraX = clamp(s.cameraX, 0.0f, 1.0f);
    s.cameraY = clamp(s.cameraY, 0.0f, 1.0f);
    s.cameraSide = clamp(s.cameraSide, 0.08f, 1.0f);
    s.overlayX = clamp(s.overlayX, 0.0f, 1.0f);
    s.overlayY = clamp(s.overlayY, 0.0f, 1.0f);
    s.overlaySide = clamp(s.overlaySide, 0.08f, 1.0f);
    s.fps = ReadInt(L"fps", 30);
    s.quality = ReadInt(L"quality", 1);
    s.cursor = ReadInt(L"cursor", 1) != 0;
    s.audio = ReadInt(L"audio", 1) != 0;
    s.indicator = ReadInt(L"indicator", 1) != 0;
    s.regionX = ReadInt(L"regionX", 0);
    s.regionY = ReadInt(L"regionY", 0);
    s.regionW = ReadInt(L"regionW", 0);
    s.regionH = ReadInt(L"regionH", 0);
    s.barX = ReadInt(L"barX", -1);
    s.barY = ReadInt(L"barY", -1);
    s.qsv = ReadInt(L"qsv", -1);
    s.qsvFfmpeg = ReadString(L"qsvFfmpeg");
    if (s.fps != 30 && s.fps != 60) s.fps = 30;
    if (s.quality < 0 || s.quality > 2) s.quality = 1;
    return s;
}

void SaveSettings(const Settings& s) {
    // Una sola escritura para toda la seccion en vez de una por clave.
    // shortcut: reescribe [ryu] entera; si algun dia hay claves ajenas, pasar a
    // escritura por clave.
    std::wstring data;
    auto add = [&](const wchar_t* key, const std::wstring& value) {
        data += key;
        data += L'=';
        data += value;
        data += L'\0';
    };
    auto addInt = [&](const wchar_t* key, int value) { add(key, std::to_wstring(value)); };
    auto addFloat = [&](const wchar_t* key, float value) {
        wchar_t buffer[32];
        swprintf_s(buffer, L"%.4f", value);
        add(key, buffer);
    };

    addInt(L"monitor", s.monitor);
    add(L"monitorDevice", s.monitorDevice);
    add(L"outputDir", s.outputDir);
    add(L"audioDevice", s.audioDevice);
    addInt(L"mic", s.mic ? 1 : 0);
    add(L"micDevice", s.micDevice);
    addInt(L"windowCapture", s.windowCapture ? 1 : 0);
    add(L"windowTitle", s.windowTitle);
    addInt(L"camera", s.camera ? 1 : 0);
    add(L"cameraDevice", s.cameraDevice);
    addFloat(L"cameraX", s.cameraX);
    addFloat(L"cameraY", s.cameraY);
    addFloat(L"cameraSide", s.cameraSide);
    addInt(L"overlayWindow", s.overlayWindow ? 1 : 0);
    add(L"overlayTitle", s.overlayTitle);
    addFloat(L"overlayX", s.overlayX);
    addFloat(L"overlayY", s.overlayY);
    addFloat(L"overlaySide", s.overlaySide);
    addInt(L"fps", s.fps);
    addInt(L"quality", s.quality);
    addInt(L"cursor", s.cursor ? 1 : 0);
    addInt(L"audio", s.audio ? 1 : 0);
    addInt(L"indicator", s.indicator ? 1 : 0);
    addInt(L"regionX", s.regionX);
    addInt(L"regionY", s.regionY);
    addInt(L"regionW", s.regionW);
    addInt(L"regionH", s.regionH);
    addInt(L"barX", s.barX);
    addInt(L"barY", s.barY);
    addInt(L"qsv", s.qsv);
    add(L"qsvFfmpeg", s.qsvFfmpeg);
    data += L'\0';

    WritePrivateProfileSectionW(L"ryu", data.c_str(), SettingsPath().c_str());
}
