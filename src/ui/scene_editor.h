#pragma once
#include <windows.h>

// Posicion de una superposicion en fracciones del lienzo.
struct OverlayPlacement {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float side = 0.25f;
};

// Editor modal sobre el lienzo: arrastra para mover, esquina para el tamano
// (1:1). Enter guarda, Esc cancela.
bool PlaceOverlays(HWND owner, const RECT& canvas, OverlayPlacement& camera,
                   OverlayPlacement& overlayWindow);
