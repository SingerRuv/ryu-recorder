#include "tray.h"

#include <shellapi.h>

static NOTIFYICONDATAW MakeIcon(HWND owner, UINT callback) {
    NOTIFYICONDATAW data = {};
    data.cbSize = sizeof(data);
    data.hWnd = owner;
    data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = callback;
    data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(data.szTip, L"Ryu Recorder");
    return data;
}

bool Tray::Create(HWND owner, UINT callbackMessage) {
    owner_ = owner;
    callback_ = callbackMessage;
    NOTIFYICONDATAW data = MakeIcon(owner, callbackMessage);
    added_ = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    return added_;
}

void Tray::Destroy() {
    if (!added_) return;
    NOTIFYICONDATAW data = MakeIcon(owner_, callback_);
    Shell_NotifyIconW(NIM_DELETE, &data);
    added_ = false;
}

void Tray::SetTooltip(const std::wstring& text) {
    NOTIFYICONDATAW data = MakeIcon(owner_, callback_);
    wcsncpy_s(data.szTip, text.c_str(), _TRUNCATE);
    if (added_) {
        Shell_NotifyIconW(NIM_MODIFY, &data);
    } else {
        added_ = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    }
}

void Tray::ShowMenu(HWND owner, bool recording, UINT idToggle, UINT idShow, UINT idExit) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, idShow, L"Mostrar");
    AppendMenuW(menu, MF_STRING, idToggle, recording ? L"Detener grabacion" : L"Grabar");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, idExit, L"Salir");

    POINT pt = {};
    GetCursorPos(&pt);
    SetForegroundWindow(owner);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, owner, nullptr);
    PostMessageW(owner, WM_NULL, 0, 0);
    DestroyMenu(menu);
}
