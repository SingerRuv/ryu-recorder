#pragma once
#include <windows.h>
#include <string>

// Icono en la bandeja del sistema.
class Tray {
public:
    bool Create(HWND owner, UINT callbackMessage);
    void Destroy();
    void SetTooltip(const std::wstring& text);
    void ShowMenu(HWND owner, bool recording, UINT idToggle, UINT idShow, UINT idExit);

private:
    HWND owner_ = nullptr;
    UINT callback_ = 0;
    bool added_ = false;
};
