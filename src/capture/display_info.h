#pragma once
#include <windows.h>
#include <string>
#include <vector>

// Una salida DXGI con datos legibles para el usuario.
struct DisplayInfo {
    int dxgiIndex = 0;
    std::wstring device;   // \\.\DISPLAY1
    std::wstring name;     // modelo del monitor, si Windows lo conoce
    RECT rect = {};
    bool primary = false;

    int width() const { return rect.right - rect.left; }
    int height() const { return rect.bottom - rect.top; }
    std::wstring title() const;     // "Pantalla 1 - 1366x768"
    std::wstring subtitle() const;  // "DELL U2412M (principal)"
};

std::vector<DisplayInfo> EnumerateDisplays();
int FindDisplayByDevice(const std::vector<DisplayInfo>& displays, const std::wstring& device);
int PrimaryDisplay(const std::vector<DisplayInfo>& displays);
