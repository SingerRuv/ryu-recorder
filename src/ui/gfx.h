#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <string>

namespace gfx {

inline Gdiplus::Color Hex(unsigned rgb, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, static_cast<BYTE>((rgb >> 16) & 0xFF),
                          static_cast<BYTE>((rgb >> 8) & 0xFF),
                          static_cast<BYTE>(rgb & 0xFF));
}

// Superficie de 32 bits con alfa premultiplicado para UpdateLayeredWindow.
struct Surface {
    int width = 0;
    int height = 0;
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    void* bits = nullptr;
    Gdiplus::Bitmap* image = nullptr;
    Gdiplus::Graphics* canvas = nullptr;

    bool Create(int w, int h);
    void Destroy();
    void Push(HWND hwnd);
};

void FillRound(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
               const Gdiplus::Color& color);
void StrokeRound(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float width,
                 const Gdiplus::Color& color);
void DrawLabel(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::RectF& r,
               const Gdiplus::Font& font, const Gdiplus::Color& color,
               Gdiplus::StringAlignment align);

}  // namespace gfx
