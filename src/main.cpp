#include "recorder.h"
#include "capture/camera_capture.h"
#include "capture/display_info.h"
#include "capture/screen_capture.h"
#include "capture/window_capture.h"
#include "encode/ffmpeg_writer.h"
#include "encode/recovery.h"
#include "ui/bar.h"
#include "ui/gfx.h"
#include "ui/indicator.h"
#include "ui/region_selector.h"
#include "ui/scene_editor.h"
#include "ui/settings.h"
#include "ui/settings_panel.h"
#include "ui/source_picker.h"
#include "ui/thumbnails.h"
#include "ui/tray.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdarg>
#include <string>
#include <vector>

#define WM_APP_TRAY (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)
#define WM_APP_ABORT (WM_APP + 3)

#define TIMER_TICK 1
#define TIMER_HIDE_IND 2

#define HOTKEY_RECORD 1
#define HOTKEY_PAUSE 2

#define IDM_RECORD 2001
#define IDM_SHOW 2002
#define IDM_EXIT 2003

enum class State { Idle, Recording, Stopping };

namespace {

HWND g_host = nullptr;
Settings g_settings;
Recorder g_recorder;
Indicator g_ind;
Tray g_tray;
Bar g_bar;
SettingsPanel g_panel;
SourcePicker g_sources;

State g_state = State::Idle;
bool g_qsv = false;
bool g_barHidden = false;
bool g_heavyWarned = false;
bool g_silentWarned = false;
bool g_closeWhenDone = false;

std::wstring g_dir;
std::wstring g_ffmpeg;
std::wstring g_output;

ULONGLONG g_activeMs = 0;
ULONGLONG g_lastTick = 0;

std::vector<DisplayInfo> g_displays;
std::vector<SettingsPanel::Card> g_cards;
std::vector<AudioCapture::Device> g_audioDevices;
std::vector<AudioCapture::Device> g_micDevices;
std::vector<CameraCapture::Device> g_cameras;

std::wstring Fmt(const wchar_t* format, ...) {
    wchar_t buffer[512];
    va_list args;
    va_start(args, format);
    vswprintf_s(buffer, format, args);
    va_end(args);
    return buffer;
}

void OpenPanel(bool refreshCards);
void RefreshBar();
void OpenSources();

std::wstring AudioDeviceLabel() {
    if (g_settings.audioDevice.empty()) return L"Predeterminado del sistema";
    for (const auto& device : g_audioDevices) {
        if (device.id == g_settings.audioDevice) return device.name;
    }
    return L"Predeterminado del sistema";
}

void RefreshAudioDevices() {
    g_audioDevices = AudioCapture::EnumerateDevices(true);
    g_micDevices = AudioCapture::EnumerateDevices(false);
}

std::wstring MicDeviceLabel() {
    if (g_settings.micDevice.empty()) return L"Predeterminado del sistema";
    for (const auto& device : g_micDevices) {
        if (device.id == g_settings.micDevice) return device.name;
    }
    return L"Predeterminado del sistema";
}

std::wstring CameraLabel() {
    if (g_cameras.empty()) return L"Predeterminada";
    if (g_settings.cameraDevice.empty()) return g_cameras.front().name;
    for (const auto& device : g_cameras) {
        if (device.id == g_settings.cameraDevice) return device.name;
    }
    return L"Predeterminada";
}

std::wstring OverlayWindowLabel() {
    return g_settings.overlayTitle.empty() ? L"Elige una ventana" : g_settings.overlayTitle;
}

std::wstring SourceLabel() {
    if (g_settings.windowCapture) {
        return g_settings.windowTitle.empty() ? L"Ventana"
                                              : L"Ventana \u00B7 " + g_settings.windowTitle;
    }
    for (const auto& display : g_displays) {
        if (display.dxgiIndex == g_settings.monitor) return display.title();
    }
    return L"Pantalla";
}

// Menu emergente con una lista de opciones. Devuelve el indice elegido o -1.
int PickFromMenu(const std::vector<std::wstring>& items) {
    if (items.empty()) return -1;
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i) {
        AppendMenuW(menu, MF_STRING, static_cast<UINT>(i + 1), items[i].c_str());
    }

    HWND owner = g_panel.IsOpen() ? g_panel.Hwnd() : g_bar.Hwnd();
    POINT pt = {};
    GetCursorPos(&pt);
    SetForegroundWindow(owner);
    const UINT command =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, owner, nullptr);
    DestroyMenu(menu);
    if (!command) return -1;
    return static_cast<int>(command) - 1;
}

void ChooseMicDevice() {
    RefreshAudioDevices();
    std::vector<std::wstring> items{ L"Predeterminado del sistema" };
    for (const auto& device : g_micDevices) items.push_back(device.name);

    const int picked = PickFromMenu(items);
    if (picked < 0) return;
    g_settings.micDevice = picked == 0 ? std::wstring() : g_micDevices[picked - 1].id;
    g_settings.mic = true;  // elegir microfono lo activa
    SaveSettings(g_settings);
    OpenPanel(false);
}

void ToggleMic() {
    g_settings.mic = !g_settings.mic;
    SaveSettings(g_settings);
    RefreshBar();
}

void ChooseCameraDevice() {
    g_cameras = CameraCapture::EnumerateDevices();
    std::vector<std::wstring> items{ L"Predeterminada" };
    for (const auto& device : g_cameras) items.push_back(device.name);

    const int picked = PickFromMenu(items);
    if (picked < 0) return;
    g_settings.cameraDevice = picked == 0 ? std::wstring() : g_cameras[picked - 1].id;
    g_settings.camera = true;  // elegir camara la activa
    SaveSettings(g_settings);
    OpenSources();
}

void ChooseAudioDevice() {
    RefreshAudioDevices();
    std::vector<std::wstring> items{ L"Predeterminado del sistema" };
    for (const auto& device : g_audioDevices) items.push_back(device.name);

    const int picked = PickFromMenu(items);
    if (picked < 0) return;
    g_settings.audioDevice = picked == 0 ? std::wstring() : g_audioDevices[picked - 1].id;
    SaveSettings(g_settings);
    OpenPanel(false);
}

HWND FindWindowByTitle(const std::wstring& title) {
    if (title.empty()) return nullptr;
    for (const auto& window : WindowCapture::EnumerateWindows()) {
        if (window.title == title) return window.hwnd;
    }
    return nullptr;
}

void ChooseWindow() {
    const std::vector<WindowInfo> windows = WindowCapture::EnumerateWindows();
    if (windows.empty()) {
        MessageBoxW(g_bar.Hwnd(), L"No hay ventanas abiertas que se puedan capturar.",
                    L"Ryu Recorder", MB_ICONINFORMATION);
        return;
    }

    std::vector<std::wstring> items;
    for (const auto& window : windows) {
        std::wstring label = window.title;
        if (!window.process.empty()) label += L"  (" + window.process + L")";
        items.push_back(std::move(label));
    }

    const int picked = PickFromMenu(items);
    if (picked < 0 || picked >= static_cast<int>(windows.size())) return;
    g_settings.windowTitle = windows[picked].title;
    g_settings.windowCapture = true;
    SaveSettings(g_settings);
    OpenPanel(false);
}

void ChooseOverlayWindow() {
    const std::vector<WindowInfo> windows = WindowCapture::EnumerateWindows();
    if (windows.empty()) {
        MessageBoxW(g_bar.Hwnd(), L"No hay ventanas abiertas que se puedan capturar.",
                    L"Ryu Recorder", MB_ICONINFORMATION);
        return;
    }

    std::vector<std::wstring> items;
    for (const auto& window : windows) {
        std::wstring label = window.title;
        if (!window.process.empty()) label += L"  (" + window.process + L")";
        items.push_back(std::move(label));
    }

    const int picked = PickFromMenu(items);
    if (picked < 0 || picked >= static_cast<int>(windows.size())) return;
    g_settings.overlayTitle = windows[picked].title;
    g_settings.overlayWindow = true;
    SaveSettings(g_settings);
    OpenSources();
}

std::wstring RecordingsDir() {
    return g_settings.outputDir.empty() ? g_dir + L"\\Grabaciones" : g_settings.outputDir;
}

void EnsureRecordingsDir() {
    CreateDirectoryW(RecordingsDir().c_str(), nullptr);
}

std::wstring PickFolder(HWND owner, const std::wstring& current) {
    BROWSEINFOW info = {};
    info.hwndOwner = owner;
    info.lpszTitle = L"Elige la carpeta donde guardar las grabaciones";
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE idl = SHBrowseForFolderW(&info);
    if (!idl) return {};
    wchar_t path[MAX_PATH] = {};
    const bool ok = SHGetPathFromIDListW(idl, path) != FALSE;
    CoTaskMemFree(idl);
    return ok ? std::wstring(path) : std::wstring();
}

std::wstring TimeText(long long ms) {
    const long long total = ms / 1000;
    return Fmt(L"%02lld:%02lld", total / 60, total % 60);
}

// Beep bloquea el hilo; en un hilo aparte no congela el dock.
void BeepAsync(int frequency, int durationMs) {
    std::thread([frequency, durationMs] { Beep(frequency, durationMs); }).detach();
}

std::wstring EncoderArgs() {
    const int kbps = g_settings.quality == 0 ? 3000 : (g_settings.quality == 2 ? 12000 : 6000);
    const std::wstring bitrate = std::to_wstring(kbps) + L"k";
    return g_qsv ? (L"-c:v h264_qsv -preset veryfast -b:v " + bitrate)
                 : (L"-c:v libx264 -preset ultrafast -b:v " + bitrate);
}

std::wstring MakeOutputPath() {
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    return RecordingsDir() + L"\\" + Fmt(L"Ryu_%04d%02d%02d_%02d%02d%02d.mp4",
                                         st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute,
                                         st.wSecond);
}

void SaveBarPosition(int x, int y) {
    g_settings.barX = x;
    g_settings.barY = y;
    SaveSettings(g_settings);
}

void ResolveMonitor() {
    g_displays = EnumerateDisplays();
    if (g_displays.empty()) return;

    int index = FindDisplayByDevice(g_displays, g_settings.monitorDevice);
    if (index < 0) {
        bool valid = false;
        for (const auto& d : g_displays) {
            if (d.dxgiIndex == g_settings.monitor) valid = true;
        }
        index = valid ? g_settings.monitor : PrimaryDisplay(g_displays);
    }
    g_settings.monitor = index;
    for (const auto& d : g_displays) {
        if (d.dxgiIndex == index) g_settings.monitorDevice = d.device;
    }
}

void BuildCards(bool withThumbnails) {
    g_cards = BuildThumbnails(g_displays, g_settings.monitor,
                              withThumbnails && g_state != State::Recording);
}

void UpdatePanel() {
    if (!g_panel.IsOpen()) return;
    g_panel.Update(g_cards, g_settings.fps, g_settings.quality, g_settings.indicator,
                   RecordingsDir(), AudioDeviceLabel(), MicDeviceLabel(),
                   g_settings.windowCapture, g_settings.windowTitle);
}

void OpenPanel(bool refreshCards) {
    // En modo ventana no se muestran tarjetas: no hace falta capturar miniaturas.
    if (!g_settings.windowCapture && (refreshCards || g_cards.empty())) BuildCards(true);
    RECT bar = g_bar.WindowRect();
    POINT anchor = { (bar.left + bar.right) / 2, bar.bottom };
    g_panel.Open(anchor, g_cards, g_settings.fps, g_settings.quality, g_settings.indicator,
                 RecordingsDir(), AudioDeviceLabel(), MicDeviceLabel(),
                 g_settings.windowCapture, g_settings.windowTitle);
}

void UpdateSources() {
    if (!g_sources.IsOpen()) return;
    g_sources.Update(SourceLabel(), g_settings.camera, CameraLabel(),
                     g_settings.overlayWindow, OverlayWindowLabel(),
                     g_state == State::Recording);
}

void OpenSources() {
    g_cameras = CameraCapture::EnumerateDevices();
    RECT bar = g_bar.WindowRect();
    POINT anchor = { (bar.left + bar.right) / 2, bar.bottom };
    g_sources.Open(anchor, SourceLabel(), g_settings.camera, CameraLabel(),
                   g_settings.overlayWindow, OverlayWindowLabel(),
                   g_state == State::Recording);
}

RECT CaptureCanvasRect() {
    if (g_settings.windowCapture) {
        HWND window = FindWindowByTitle(g_settings.windowTitle);
        RECT rect = {};
        if (window && GetWindowRect(window, &rect) && rect.right > rect.left &&
            rect.bottom > rect.top) {
            return rect;
        }
    }
    for (const auto& display : g_displays) {
        if (display.dxgiIndex == g_settings.monitor) return display.rect;
    }
    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    return work;
}

void PlaceOverlaysNow() {
    if (g_state != State::Idle) {
        MessageBoxW(g_bar.Hwnd(), L"Deten la grabacion para colocar las superposiciones.",
                    L"Ryu Recorder", MB_ICONINFORMATION);
        return;
    }
    if (!g_settings.camera && !g_settings.overlayWindow) {
        MessageBoxW(g_bar.Hwnd(), L"Activa la camara o la ventana superpuesta primero.",
                    L"Ryu Recorder", MB_ICONINFORMATION);
        return;
    }

    OverlayPlacement camera;
    camera.active = g_settings.camera;
    camera.x = g_settings.cameraX;
    camera.y = g_settings.cameraY;
    camera.side = g_settings.cameraSide;

    OverlayPlacement overlay;
    overlay.active = g_settings.overlayWindow;
    overlay.x = g_settings.overlayX;
    overlay.y = g_settings.overlayY;
    overlay.side = g_settings.overlaySide;

    g_sources.Close();
    if (!PlaceOverlays(g_bar.Hwnd(), CaptureCanvasRect(), camera, overlay)) {
        OpenSources();
        return;
    }

    if (camera.active) {
        g_settings.cameraX = camera.x;
        g_settings.cameraY = camera.y;
        g_settings.cameraSide = camera.side;
    }
    if (overlay.active) {
        g_settings.overlayX = overlay.x;
        g_settings.overlayY = overlay.y;
        g_settings.overlaySide = overlay.side;
    }
    SaveSettings(g_settings);
    OpenSources();
}

void RefreshBar() {
    const Bar::State state = g_state == State::Idle
        ? Bar::State::Idle
        : (g_recorder.Paused() ? Bar::State::Paused : Bar::State::Recording);
    g_bar.SetState(state, g_settings.audio, g_settings.cursor, g_settings.mic,
                   !g_settings.windowCapture && g_settings.regionW > 0);
}

void StartRecording() {
    if (g_state != State::Idle) return;

    ResolveMonitor();

    HWND window = nullptr;
    if (g_settings.windowCapture) {
        window = FindWindowByTitle(g_settings.windowTitle);
        if (!window) {
            MessageBoxW(g_bar.Hwnd(),
                        L"No encuentro la ventana elegida.\n"
                        L"Abre Ajustes > Ventana y elige otra.",
                        L"Ryu Recorder", MB_ICONINFORMATION);
            return;
        }
        if (IsIconic(window)) {
            MessageBoxW(g_bar.Hwnd(),
                        L"La ventana esta minimizada.\n"
                        L"Restauerala para poder grabarla.",
                        L"Ryu Recorder", MB_ICONINFORMATION);
            return;
        }
    }

    HWND overlayHwnd = nullptr;
    if (g_settings.overlayWindow) {
        overlayHwnd = FindWindowByTitle(g_settings.overlayTitle);
        if (!overlayHwnd) {
            MessageBoxW(g_bar.Hwnd(),
                        L"No encuentro la ventana superpuesta.\n"
                        L"Se grabara sin ella.",
                        L"Ryu Recorder", MB_ICONINFORMATION);
        }
    }
    if (g_settings.camera && CameraCapture::EnumerateDevices().empty()) {
        MessageBoxW(g_bar.Hwnd(),
                    L"No hay ninguna camara conectada.\n"
                    L"Se grabara sin camara.",
                    L"Ryu Recorder", MB_ICONINFORMATION);
    }

    g_output = MakeOutputPath();

    int captureWidth = 0;
    int captureHeight = 0;
    if (window) {
        RECT rect = {};
        GetWindowRect(window, &rect);
        captureWidth = rect.right - rect.left;
        captureHeight = rect.bottom - rect.top;
    } else {
        for (const auto& display : g_displays) {
            if (display.dxgiIndex == g_settings.monitor) {
                captureWidth = display.width();
                captureHeight = display.height();
                break;
            }
        }
    }

    // Aviso una vez si la combinacion resolution + fps es demasiado exigente.
    if (captureWidth > 0 && captureHeight > 0 && !g_heavyWarned &&
        static_cast<double>(captureWidth) * captureHeight * g_settings.fps > 80e6) {
        g_heavyWarned = true;
        const std::wstring message = Fmt(
            L"%dx%d a %d fps es mucha carga para este equipo.\n\n"
            L"El codificador puede no seguir el ritmo y la grabacion se cortaria\n"
            L"antes de tiempo. Con 30 fps suele ir bien.",
            captureWidth, captureHeight, g_settings.fps);
        MessageBoxW(g_bar.Hwnd(), message.c_str(), L"Ryu Recorder", MB_ICONINFORMATION);
    }

    Recorder::Config config;
    config.ffmpeg = g_ffmpeg;
    config.encoderArgs = EncoderArgs();
    config.fps = g_settings.fps;
    config.monitor = g_settings.monitor;
    config.audio = g_settings.audio;
    config.cursor = g_settings.cursor;
    config.audioDevice = g_settings.audioDevice;
    config.mic = g_settings.mic;
    config.micDevice = g_settings.micDevice;
    config.useWindow = window != nullptr;
    config.window = window;
    config.camera = g_settings.camera;
    config.cameraDevice = g_settings.cameraDevice;
    config.cameraX = g_settings.cameraX;
    config.cameraY = g_settings.cameraY;
    config.cameraSide = g_settings.cameraSide;
    config.overlayWindow = g_settings.overlayWindow;
    config.overlayHwnd = overlayHwnd;
    config.overlayX = g_settings.overlayX;
    config.overlayY = g_settings.overlayY;
    config.overlaySide = g_settings.overlaySide;
    config.regionX = g_settings.regionX;
    config.regionY = g_settings.regionY;
    config.regionW = g_settings.regionW;
    config.regionH = g_settings.regionH;
    config.output = g_output;
    config.insetCapture = g_settings.indicator && !g_ind.CanExclude();

    std::wstring error;
    if (!g_recorder.Start(config, error)) {
        MessageBoxW(g_bar.Hwnd(), error.c_str(), L"Ryu Recorder", MB_ICONERROR);
        return;
    }

    g_state = State::Recording;
    g_activeMs = 0;
    g_lastTick = GetTickCount64();
    g_panel.Close();
    g_sources.Close();
    KillTimer(g_host, TIMER_HIDE_IND);
    SetTimer(g_host, TIMER_TICK, 250, nullptr);

    if (g_settings.indicator) {
        g_ind.SetState(Indicator::State::Recording, g_recorder.CaptureScreenRect());
    }

    // Si el dock no se puede excluir de la captura, se oculta mientras graba.
    if (!g_bar.Excluded()) {
        g_bar.Show(false);
        g_barHidden = true;
    }

    RefreshBar();
    if (!g_recorder.OverlayWarning().empty()) g_bar.SetHint(L"Sin superposicion");
    BeepAsync(900, 70);
}

void StopRecording() {
    if (g_state != State::Recording) return;
    g_state = State::Stopping;
    KillTimer(g_host, TIMER_TICK);

    if (g_settings.indicator) {
        g_ind.SetState(Indicator::State::Stopped, g_recorder.CaptureScreenRect());
    }

    g_recorder.StopAsync([](bool ok, const std::wstring&) {
        PostMessageW(g_host, WM_APP_DONE, ok ? 1 : 0, 0);
    });
}

void OnRecordingDone(bool ok) {
    const bool lost = g_recorder.AccessLost();
    const bool windowClosed = g_recorder.WindowClosed();
    const bool partial = g_recorder.Partial();
    const bool encoderFailed = g_recorder.EncoderFailed();
    g_state = State::Idle;

    if (g_barHidden) {
        g_bar.Show(true);
        g_barHidden = false;
    }

    if (lost) {
        MessageBoxW(g_bar.Hwnd(),
                    L"Se desconecto la pantalla durante la grabacion.\n"
                    L"El video se guardo hasta ese punto.",
                    L"Ryu Recorder", MB_ICONWARNING);
    } else if (windowClosed) {
        MessageBoxW(g_bar.Hwnd(),
                    L"La ventana se cerro durante la grabacion.\n"
                    L"El video se guardo hasta ese punto.",
                    L"Ryu Recorder", MB_ICONWARNING);
    } else if (ok && partial) {
        MessageBoxW(g_bar.Hwnd(),
                    L"El codificador no pudo seguir el ritmo y la grabacion se corto antes\n"
                    L"de tiempo. Se guardo lo que dio tiempo a codificar.\n\n"
                    L"Prueba con 30 fps o una resolucion menor.",
                    L"Ryu Recorder", MB_ICONWARNING);
    } else if (!ok) {
        if (encoderFailed) {
            MessageBoxW(g_bar.Hwnd(),
                        L"El codificador se detuvo y no se pudo escribir el video.\n\n"
                        L"Prueba con 30 fps o una resolucion menor.",
                        L"Ryu Recorder", MB_ICONERROR);
        } else {
            MessageBoxW(g_bar.Hwnd(), L"No se pudo guardar la grabacion.",
                        L"Ryu Recorder", MB_ICONERROR);
        }
    } else if (g_recorder.HadAudio() && g_recorder.AudioPeak() < 0.001f && g_activeMs > 3000 &&
               !g_silentWarned) {
        g_silentWarned = true;
        const std::wstring message =
            L"No se capto ningun sonido del dispositivo:\n\n" + AudioDeviceLabel() +
            L"\n\nSi el audio salia por otro dispositivo, cambialo en Ajustes > Audio.";
        MessageBoxW(g_bar.Hwnd(), message.c_str(), L"Ryu Recorder", MB_ICONINFORMATION);
    }

    g_bar.SetHint(ok ? L"Guardado" : L"Error");
    if (g_settings.indicator) {
        SetTimer(g_host, TIMER_HIDE_IND, 2000, nullptr);
    }
    RefreshBar();
    BeepAsync(600, 70);

    if (g_closeWhenDone) DestroyWindow(g_host);
}

void TogglePause() {
    if (g_state != State::Recording) return;

    if (g_recorder.Paused()) {
        g_recorder.Resume();
        g_lastTick = GetTickCount64();
    } else {
        g_activeMs += GetTickCount64() - g_lastTick;
        g_lastTick = GetTickCount64();
        g_recorder.Pause();
    }

    if (g_settings.indicator) {
        g_ind.SetState(g_recorder.Paused() ? Indicator::State::Paused
                                           : Indicator::State::Recording,
                       g_recorder.CaptureScreenRect());
    }
    RefreshBar();
}

void ToggleAudio() {
    g_settings.audio = !g_settings.audio;
    SaveSettings(g_settings);
    RefreshBar();
}

void ToggleCursor() {
    g_settings.cursor = !g_settings.cursor;
    SaveSettings(g_settings);
    RefreshBar();
}

void PickRegion() {
    if (g_state != State::Idle) return;
    g_panel.Close();

    RECT sel = {};
    const bool picked = SelectRegion(nullptr, sel);
    if (!picked) return;

    std::vector<RECT> rects;
    ScreenCapture::EnumerateMonitorRects(rects);
    if (rects.empty()) return;

    const POINT center = { (sel.left + sel.right) / 2, (sel.top + sel.bottom) / 2 };
    size_t index = 0;
    for (size_t i = 0; i < rects.size(); ++i) {
        if (PtInRect(&rects[i], center)) {
            index = i;
            break;
        }
    }
    const RECT mon = rects[index];

    RECT local = { sel.left - mon.left, sel.top - mon.top,
                   sel.right - mon.left, sel.bottom - mon.top };
    if (local.left < 0) local.left = 0;
    if (local.top < 0) local.top = 0;
    if (local.right > mon.right - mon.left) local.right = mon.right - mon.left;
    if (local.bottom > mon.bottom - mon.top) local.bottom = mon.bottom - mon.top;

    const int w = (local.right - local.left) & ~1;
    const int h = (local.bottom - local.top) & ~1;
    if (w < 16 || h < 16) return;

    g_settings.regionX = local.left & ~1;
    g_settings.regionY = local.top & ~1;
    g_settings.regionW = w;
    g_settings.regionH = h;

    const auto& display = g_displays[index < g_displays.size() ? index : 0];
    g_settings.monitor = display.dxgiIndex;
    g_settings.monitorDevice = display.device;
    g_settings.windowCapture = false;

    SaveSettings(g_settings);
    RefreshBar();
}

void ShowPopupMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_RECORD,
                g_state == State::Recording ? L"Detener" : L"Grabar");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Salir");

    POINT pt = {};
    GetCursorPos(&pt);
    SetForegroundWindow(g_host);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                        pt.x, pt.y, 0, g_host, nullptr);
    DestroyMenu(menu);
    if (command) PostMessageW(g_host, WM_COMMAND, command, 0);
}

LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_TIMER:
        if (wParam == TIMER_TICK && g_state == State::Recording) {
            const ULONGLONG now = GetTickCount64();
            if (!g_recorder.Paused()) g_activeMs += now - g_lastTick;
            g_lastTick = now;
            g_bar.SetTimerText(TimeText(static_cast<long long>(g_activeMs)));
            RefreshBar();
            // El marco sigue a la ventana si se mueve (solo repinta si cambio).
            if (g_settings.indicator) {
                g_ind.SetState(g_recorder.Paused() ? Indicator::State::Paused
                                                   : Indicator::State::Recording,
                               g_recorder.CaptureScreenRect());
            }
        } else if (wParam == TIMER_HIDE_IND) {
            KillTimer(hwnd, TIMER_HIDE_IND);
            g_ind.Hide();
        }
        return 0;

    case WM_HOTKEY:
        if (wParam == HOTKEY_RECORD) {
            if (g_state == State::Idle) StartRecording();
            else if (g_state == State::Recording) StopRecording();
        } else if (wParam == HOTKEY_PAUSE) {
            TogglePause();
        }
        return 0;

    case WM_APP_TRAY:
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
            g_bar.Show(true);
        } else if (lParam == WM_RBUTTONUP) {
            g_tray.ShowMenu(hwnd, g_state == State::Recording, IDM_RECORD, IDM_SHOW, IDM_EXIT);
        }
        return 0;

    case WM_APP_DONE:
        OnRecordingDone(wParam != 0);
        return 0;

    case WM_APP_ABORT:
        // El codificador dejo de aceptar datos: se cierra la sesion sola.
        if (g_state == State::Recording) StopRecording();
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_RECORD:
            if (g_state == State::Idle) StartRecording();
            else if (g_state == State::Recording) StopRecording();
            return 0;
        case IDM_SHOW:
            g_bar.Show(true);
            return 0;
        case IDM_EXIT:
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        if (g_state == State::Recording) {
            g_closeWhenDone = true;
            StopRecording();
            return 0;
        }
        if (g_state == State::Stopping) {
            g_closeWhenDone = true;
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void OfferRecovery() {
    Orphan orphan;
    if (!FindOrphan(RecordingsDir(), orphan) && !FindOrphan(g_dir, orphan)) return;

    const std::wstring question = Fmt(
        L"Se encontro una grabacion sin terminar (%.1f MB).\n\n%s\n\nQuieres reconstruirla como MP4?",
        static_cast<double>(orphan.bytes) / (1024.0 * 1024.0), orphan.video.c_str());
    if (MessageBoxW(g_bar.Hwnd(), question.c_str(), L"Ryu Recorder",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return;
    }

    std::wstring error;
    if (RecoverOrphan(g_ffmpeg, orphan, error)) {
        MessageBoxW(g_bar.Hwnd(), orphan.target.c_str(), L"Recuperado", MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(g_bar.Hwnd(), error.c_str(), L"Ryu Recorder", MB_ICONERROR);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    Gdiplus::GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken = 0;
    Gdiplus::GdiplusStartup(&gdiToken, &gdiInput, nullptr);

    // Todos los ffmpeg hijos viven en este job: si la app se cierra, incluso a
    // la fuerza, Windows los termina con ella. Evita procesos huerfanos.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        AssignProcessToJobObject(job, GetCurrentProcess());
    }

    // Una sola instancia: dos copias se pelearÃ­an por el hotkey y los .part.
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\RyuRecorderSingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        return 0;
    }

    g_dir = ExeDir();
    g_settings = LoadSettings();
    EnsureRecordingsDir();
    g_ffmpeg = FfmpegWriter::FindFfmpeg();
    if (g_settings.qsv >= 0 && g_settings.qsvFfmpeg == g_ffmpeg) {
        g_qsv = g_settings.qsv != 0;
    } else {
        g_qsv = FfmpegWriter::HasQsv(g_ffmpeg);
        g_settings.qsv = g_qsv ? 1 : 0;
        g_settings.qsvFfmpeg = g_ffmpeg;
        SaveSettings(g_settings);
    }
    ResolveMonitor();
    RefreshAudioDevices();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"RyuHostWnd";
    RegisterClassExW(&wc);

    // Ventana oculta que recibe atajos, temporizadores y mensajes de la bandeja.
    g_host = CreateWindowExW(0, L"RyuHostWnd", L"Ryu Host", WS_POPUP,
                             0, 0, 0, 0, nullptr, nullptr, instance, nullptr);

    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int defaultX = work.left + (work.right - work.left - 400) / 2;
    const int barX = g_settings.barX >= 0 ? g_settings.barX : defaultX;
    const int barY = g_settings.barY >= 0 ? g_settings.barY : work.top + 12;

    Bar::Actions barActions;
    barActions.onRecord = [] {
        if (g_state == State::Idle) StartRecording();
        else if (g_state == State::Recording) StopRecording();
    };
    barActions.onPause = [] { TogglePause(); };
    barActions.onRegion = [] { PickRegion(); };
    barActions.onAudio = [] { ToggleAudio(); };
    barActions.onCursor = [] { ToggleCursor(); };
    barActions.onMic = [] { ToggleMic(); };
    barActions.onSettings = [] { OpenPanel(false); };
    barActions.onFolder = [] {
        ShellExecuteW(nullptr, L"open", RecordingsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    };
    barActions.onMoved = [](int x, int y) { SaveBarPosition(x, y); };
    barActions.onMenu = [] { ShowPopupMenu(); };

    g_bar.Create(instance, barActions, barX, barY);

    SettingsPanel::Actions panelActions;
    panelActions.onMonitor = [](int index) {
        for (const auto& d : g_displays) {
            if (d.dxgiIndex == index) {
                g_settings.monitor = index;
                g_settings.monitorDevice = d.device;
                break;
            }
        }
        SaveSettings(g_settings);
        for (auto& card : g_cards) card.selected = card.index == index;
        UpdatePanel();
    };
    panelActions.onFps = [](int fps) {
        g_settings.fps = fps;
        SaveSettings(g_settings);
        UpdatePanel();
    };
    panelActions.onQuality = [](int quality) {
        g_settings.quality = quality;
        SaveSettings(g_settings);
        UpdatePanel();
    };
    panelActions.onIndicator = [](bool on) {
        g_settings.indicator = on;
        SaveSettings(g_settings);
        UpdatePanel();
    };
    panelActions.onRefresh = [] { OpenPanel(true); };
    panelActions.onAudio = [] { ChooseAudioDevice(); };
    panelActions.onMic = [] { ChooseMicDevice(); };
    panelActions.onSource = [](int index) {
        g_settings.windowCapture = index == 1;
        SaveSettings(g_settings);
        UpdatePanel();
    };
    panelActions.onWindow = [] { ChooseWindow(); };
    panelActions.onAdvanced = [] {
        g_panel.Close();
        OpenSources();
    };
    panelActions.onFolder = [] {
        const std::wstring chosen = PickFolder(g_bar.Hwnd(), RecordingsDir());
        if (chosen.empty()) return;
        g_settings.outputDir = chosen;
        SaveSettings(g_settings);
        EnsureRecordingsDir();
        OpenPanel(false);
    };

    g_panel.Create(instance, panelActions);

    SourcePicker::Actions sourceActions;
    sourceActions.onCameraToggle = [] {
        g_settings.camera = !g_settings.camera;
        SaveSettings(g_settings);
        UpdateSources();
    };
    sourceActions.onCameraDevice = [] { ChooseCameraDevice(); };
    sourceActions.onWindowToggle = [] {
        g_settings.overlayWindow = !g_settings.overlayWindow;
        SaveSettings(g_settings);
        UpdateSources();
    };
    sourceActions.onWindowPick = [] { ChooseOverlayWindow(); };
    sourceActions.onPlace = [] { PlaceOverlaysNow(); };
    g_sources.Create(instance, sourceActions);

    g_ind.Create(instance);
    g_tray.Create(g_host, WM_APP_TRAY);

    g_recorder.SetOnEncoderFailed([] { PostMessageW(g_host, WM_APP_ABORT, 0, 0); });

    RegisterHotKey(g_host, HOTKEY_RECORD, MOD_CONTROL | MOD_ALT, 'R');
    RegisterHotKey(g_host, HOTKEY_PAUSE, MOD_CONTROL | MOD_ALT, 'P');

    g_bar.Show(true);
    RefreshBar();

    OfferRecovery();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    UnregisterHotKey(g_host, HOTKEY_RECORD);
    UnregisterHotKey(g_host, HOTKEY_PAUSE);
    g_ind.Destroy();
    g_sources.Destroy();
    g_panel.Destroy();
    g_bar.Destroy();
    g_tray.Destroy();
    if (g_host) DestroyWindow(g_host);
    if (mutex) CloseHandle(mutex);
    Gdiplus::GdiplusShutdown(gdiToken);
    return 0;
}


