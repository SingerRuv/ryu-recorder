#include "gfx.h"

namespace gfx {

bool Surface::Create(int w, int h) {
    Destroy();
    width = w;
    height = h;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screen = GetDC(nullptr);
    bitmap = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!bitmap) return false;

    dc = CreateCompatibleDC(nullptr);
    SelectObject(dc, bitmap);

    image = new Gdiplus::Bitmap(w, h, w * 4, PixelFormat32bppPARGB,
                                static_cast<BYTE*>(bits));
    canvas = new Gdiplus::Graphics(image);
    canvas->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    canvas->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    canvas->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    return true;
}

void Surface::Destroy() {
    delete canvas;
    canvas = nullptr;
    delete image;
    image = nullptr;
    if (dc) {
        DeleteDC(dc);
        dc = nullptr;
    }
    if (bitmap) {
        DeleteObject(bitmap);
        bitmap = nullptr;
    }
    bits = nullptr;
}

void Surface::Push(HWND hwnd) {
    HDC screen = GetDC(nullptr);
    POINT src = { 0, 0 };
    SIZE size = { width, height };
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    // pptDst nulo: conserva la posicion que se fijo con SetWindowPos.
    UpdateLayeredWindow(hwnd, screen, nullptr, &size, dc, &src, 0, &blend, ULW_ALPHA);
    ReleaseDC(nullptr, screen);
}

void FillRound(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
               const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    const float d = radius * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();

    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

void StrokeRound(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float width,
                 const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    const float d = radius * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();

    Gdiplus::Pen pen(color, width);
    g.DrawPath(&pen, &path);
}

void DrawLabel(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::RectF& r,
               const Gdiplus::Font& font, const Gdiplus::Color& color,
               Gdiplus::StringAlignment align) {
    Gdiplus::StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    Gdiplus::SolidBrush brush(color);
    g.DrawString(text.c_str(), -1, &font, r, &format, &brush);
}

}  // namespace gfx
