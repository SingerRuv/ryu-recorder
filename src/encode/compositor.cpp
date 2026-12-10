#include "compositor.h"

#include <cstring>

void OverlayFrame::StoreSquare(const uint8_t* data, int width, int height, int size) {
    if (!data || width <= 0 || height <= 0 || size <= 0) return;

    std::lock_guard<std::mutex> lock(mutex);
    this->width = size;
    this->height = size;
    pixels.resize(static_cast<size_t>(size) * size * 4);

    const int sourceSize = width < height ? width : height;
    const int sourceX = (width - sourceSize) / 2;
    const int sourceY = (height - sourceSize) / 2;
    for (int row = 0; row < size; ++row) {
        const int sourceRow = sourceY + row * sourceSize / size;
        const uint8_t* source = data + static_cast<size_t>(sourceRow) * width * 4;
        uint8_t* dest = pixels.data() + static_cast<size_t>(row) * size * 4;
        for (int column = 0; column < size; ++column) {
            memcpy(dest + column * 4, source + (sourceX + column * sourceSize / size) * 4, 4);
        }
    }
}

void DrawOverlay(uint8_t* canvas, int canvasWidth, int canvasHeight, OverlayFrame& frame,
                 float x, float y, float side, bool mirror, bool swapRedBlue) {
    if (!canvas || canvasWidth <= 0 || canvasHeight <= 0) return;

    std::lock_guard<std::mutex> lock(frame.mutex);
    if (frame.pixels.empty() || frame.width <= 0 || frame.height <= 0) return;

    int size = static_cast<int>(side * canvasHeight + 0.5f);
    if (size < 32) size = 32;
    if (size > canvasWidth) size = canvasWidth;
    if (size > canvasHeight) size = canvasHeight;

    int left = static_cast<int>(x * canvasWidth + 0.5f);
    int top = static_cast<int>(y * canvasHeight + 0.5f);
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (left + size > canvasWidth) left = canvasWidth - size;
    if (top + size > canvasHeight) top = canvasHeight - size;

    // Cuadrado centrado dentro del frame original.
    const int sourceSize = frame.width < frame.height ? frame.width : frame.height;
    const int sourceX = (frame.width - sourceSize) / 2;
    const int sourceY = (frame.height - sourceSize) / 2;

    for (int row = 0; row < size; ++row) {
        const int sourceRow = sourceY + row * sourceSize / size;
        const uint8_t* source =
            frame.pixels.data() + static_cast<size_t>(sourceRow) * frame.width * 4;
        uint8_t* dest = canvas + (static_cast<size_t>(top + row) * canvasWidth + left) * 4;
        for (int column = 0; column < size; ++column) {
            int sourceColumn = sourceX + column * sourceSize / size;
            if (mirror) sourceColumn = 2 * sourceX + sourceSize - 1 - sourceColumn;
            const uint8_t* pixel = source + static_cast<size_t>(sourceColumn) * 4;
            uint8_t* out = dest + column * 4;
            if (swapRedBlue) {
                out[0] = pixel[2];
                out[1] = pixel[1];
                out[2] = pixel[0];
                out[3] = pixel[3];
            } else {
                memcpy(out, pixel, 4);
            }
        }
    }
}
