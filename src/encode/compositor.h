#pragma once
#include <cstdint>
#include <mutex>
#include <vector>

// Ultimo frame de una fuente superpuesta, protegido porque lo escribe su hilo
// de captura y lo lee el hilo de video.
struct OverlayFrame {
    // Guarda el frame ya recortado a un cuadrado de `size` (menos copia y menos
    // memoria que guardar la ventana entera).
    void StoreSquare(const uint8_t* data, int width, int height, int size);

    std::mutex mutex;
    std::vector<uint8_t> pixels;
    int width = 0;
    int height = 0;
};

// Pega el frame como un cuadrado 1:1 encima del lienzo BGRA. x, y y side son
// fracciones del lienzo; el origen se recorta al centro. swapRedBlue para
// lienzos RGBA.
void DrawOverlay(uint8_t* canvas, int canvasWidth, int canvasHeight, OverlayFrame& frame,
                 float x, float y, float side, bool mirror, bool swapRedBlue);

