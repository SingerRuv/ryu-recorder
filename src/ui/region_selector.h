#pragma once
#include <windows.h>

// Overlay a pantalla completa para elegir un rectangulo.
// Devuelve true y el rectangulo en coordenadas de pantalla, o false si se cancela.
bool SelectRegion(HWND owner, RECT& screenRect);
