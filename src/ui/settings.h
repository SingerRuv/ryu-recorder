#pragma once
#include <string>

struct Settings {
    int monitor = 0;
    std::wstring monitorDevice;   // "\\.\DISPLAY1": mas estable que el indice
    std::wstring outputDir;       // vacio = <exe>\Grabaciones
    std::wstring audioDevice;     // id del endpoint; vacio = predeterminado
    bool mic = false;
    std::wstring micDevice;
    bool windowCapture = false;   // false = pantalla, true = ventana
    std::wstring windowTitle;     // ultima ventana elegida

    // Superposiciones (maximo una camara y una ventana). Posicion y lado en
    // fracciones del lienzo.
    bool camera = false;
    std::wstring cameraDevice;
    float cameraX = 0.72f;
    float cameraY = 0.70f;
    float cameraSide = 0.25f;
    bool overlayWindow = false;
    std::wstring overlayTitle;
    float overlayX = 0.03f;
    float overlayY = 0.70f;
    float overlaySide = 0.25f;

    int fps = 30;
    int quality = 1;      // 0 = baja, 1 = media, 2 = alta
    bool cursor = true;
    bool audio = true;
    bool indicator = true;
    int regionX = 0;
    int regionY = 0;
    int regionW = 0;      // 0 = pantalla completa
    int regionH = 0;
    int barX = -1;        // -1 = colocar por defecto
    int barY = -1;
    int qsv = -1;         // -1 sin comprobar, 0 no, 1 si
    std::wstring qsvFfmpeg;  // ruta con la que se comprobo
};

std::wstring ExeDir();
std::wstring SettingsPath();
Settings LoadSettings();
void SaveSettings(const Settings& settings);
