#include "display_info.h"

#include <d3d11.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

int TrailingNumber(const std::wstring& device, int fallback) {
    int value = 0;
    bool found = false;
    for (size_t i = device.size(); i > 0; --i) {
        const wchar_t c = device[i - 1];
        if (c >= L'0' && c <= L'9') {
            value += (c - L'0') * (found ? 10 : 1);
            found = true;
        } else {
            break;
        }
    }
    return found ? value : fallback;
}

}  // namespace

std::wstring DisplayInfo::title() const {
    return L"Pantalla " + std::to_wstring(TrailingNumber(device, dxgiIndex + 1)) +
           L"  -  " + std::to_wstring(width()) + L"x" + std::to_wstring(height());
}

std::wstring DisplayInfo::subtitle() const {
    std::wstring text = name.empty() ? device : name;
    if (primary) text += L"  (principal)";
    return text;
}

std::vector<DisplayInfo> EnumerateDisplays() {
    std::vector<DisplayInfo> displays;

    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return displays;

    int index = 0;
    for (UINT a = 0;; ++a) {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(a, &adapter) == DXGI_ERROR_NOT_FOUND) break;
        for (UINT o = 0;; ++o) {
            ComPtr<IDXGIOutput> output;
            if (adapter->EnumOutputs(o, &output) == DXGI_ERROR_NOT_FOUND) break;

            DXGI_OUTPUT_DESC desc = {};
            output->GetDesc(&desc);

            DisplayInfo info;
            info.dxgiIndex = index++;
            info.rect = desc.DesktopCoordinates;

            const POINT center = { (info.rect.left + info.rect.right) / 2,
                                   (info.rect.top + info.rect.bottom) / 2 };
            HMONITOR monitor = MonitorFromPoint(center, MONITOR_DEFAULTTONEAREST);
            MONITORINFOEXW mi = {};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(monitor, &mi)) {
                info.device = mi.szDevice;
                info.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;

                DISPLAY_DEVICEW dd = {};
                dd.cb = sizeof(dd);
                if (EnumDisplayDevicesW(mi.szDevice, 0, &dd, 0) && dd.DeviceString[0]) {
                    info.name = dd.DeviceString;
                }
            }
            displays.push_back(info);
        }
    }
    return displays;
}

int FindDisplayByDevice(const std::vector<DisplayInfo>& displays, const std::wstring& device) {
    if (device.empty()) return -1;
    for (size_t i = 0; i < displays.size(); ++i) {
        if (displays[i].device == device) return displays[i].dxgiIndex;
    }
    return -1;
}

int PrimaryDisplay(const std::vector<DisplayInfo>& displays) {
    for (const auto& d : displays) {
        if (d.primary) return d.dxgiIndex;
    }
    return displays.empty() ? 0 : displays.front().dxgiIndex;
}
