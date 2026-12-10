#include "screen_capture.h"

#include "display_info.h"

#include <chrono>
#include <cstring>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

bool IsBlackFrame(const std::vector<uint8_t>& buffer) {
    const auto* pixels = reinterpret_cast<const uint32_t*>(buffer.data());
    const size_t count = buffer.size() / 4;
    for (size_t i = 0; i < count; i += 64) {
        if (pixels[i] & 0x00FFFFFFu) return false;
    }
    return true;
}

// El icono del cursor se guarda hasta que cambia, para no crear y borrar dos
// bitmaps de GDI en cada frame.
struct CursorState {
    HCURSOR handle = nullptr;
    ICONINFO info = {};
    bool valid = false;

    void Reset() {
        if (valid) {
            if (info.hbmColor) DeleteObject(info.hbmColor);
            if (info.hbmMask) DeleteObject(info.hbmMask);
        }
        info = {};
        valid = false;
        handle = nullptr;
    }
};

bool EnsureCursorInfo(CursorState& state, HCURSOR handle) {
    if (state.valid && state.handle == handle) return true;
    state.Reset();
    if (!GetIconInfo(handle, &state.info)) return false;
    state.handle = handle;
    state.valid = true;
    return true;
}

// Dibuja el puntero sobre el DC y devuelve la zona que ocupa (para poder
// restaurarla despues sin copiar el frame entero).
RECT DrawCursor(HDC dc, CursorState& cursor, HCURSOR handle, int originX, int originY) {
    if (!EnsureCursorInfo(cursor, handle)) return {};

    POINT pt = {};
    GetCursorPos(&pt);
    const int x = pt.x - originX - static_cast<int>(cursor.info.xHotspot);
    const int y = pt.y - originY - static_cast<int>(cursor.info.yHotspot);
    DrawIconEx(dc, x, y, handle, 0, 0, 0, nullptr, DI_NORMAL);

    // 64x64 cubre cualquier cursor de Windows con margen.
    RECT r = { x, y, x + 64, y + 64 };
    return r;
}

RECT ClampRect(RECT r, int width, int height) {
    if (r.left < 0) r.left = 0;
    if (r.top < 0) r.top = 0;
    if (r.right > width) r.right = width;
    if (r.bottom > height) r.bottom = height;
    if (r.right < r.left) r.right = r.left;
    if (r.bottom < r.top) r.bottom = r.top;
    return r;
}

void CopyRect(const std::vector<uint8_t>& src, void* dst, const RECT& r, int width) {
    const size_t rowBytes = static_cast<size_t>(r.right - r.left) * 4;
    for (int y = r.top; y < r.bottom; ++y) {
        memcpy(static_cast<uint8_t*>(dst) + static_cast<size_t>(y) * width * 4 + r.left * 4,
               src.data() + static_cast<size_t>(y) * width * 4 + r.left * 4, rowBytes);
    }
}

}  // namespace

void ScreenCapture::EnumerateMonitorRects(std::vector<RECT>& rects) {
    rects.clear();
    for (const auto& display : EnumerateDisplays()) rects.push_back(display.rect);
}

RECT ScreenCapture::RegionScreen() const {
    RECT r = { originX_ + regionX_, originY_ + regionY_,
               originX_ + regionX_ + regionW_, originY_ + regionY_ + regionH_ };
    return r;
}

bool ScreenCapture::Init(int outputIndex, std::wstring& error) {
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        error = L"No se pudo enumerar las pantallas.";
        return false;
    }

    // Se busca la salida n-esima global y se crea el dispositivo en su adaptador,
    // que es lo que exige Desktop Duplication.
    ComPtr<IDXGIAdapter1> targetAdapter;
    ComPtr<IDXGIOutput> targetOutput;
    int index = 0;
    bool found = false;
    for (UINT a = 0; a < 64 && !found; ++a) {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(a, &adapter) == DXGI_ERROR_NOT_FOUND) break;
        for (UINT o = 0;; ++o) {
            ComPtr<IDXGIOutput> output;
            if (adapter->EnumOutputs(o, &output) == DXGI_ERROR_NOT_FOUND) break;
            if (index++ == outputIndex) {
                targetAdapter = adapter;
                targetOutput = output;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        error = L"No existe ese monitor.";
        return false;
    }

    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(targetAdapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                                   nullptr, 0, D3D11_SDK_VERSION,
                                   &device_, &featureLevel, &context_);
    if (FAILED(hr)) {
        error = L"No se pudo crear el dispositivo Direct3D 11.";
        return false;
    }

    targetOutput.As(&output_);
    hr = output_->DuplicateOutput(device_.Get(), &duplication_);
    if (FAILED(hr)) {
        error = L"El sistema no permite duplicar esa pantalla.";
        return false;
    }

    DXGI_OUTDUPL_DESC desc = {};
    duplication_->GetDesc(&desc);
    monWidth_ = static_cast<int>(desc.ModeDesc.Width);
    monHeight_ = static_cast<int>(desc.ModeDesc.Height);

    DXGI_OUTPUT_DESC outDesc = {};
    targetOutput->GetDesc(&outDesc);
    originX_ = outDesc.DesktopCoordinates.left;
    originY_ = outDesc.DesktopCoordinates.top;

    if (desc.ModeDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM) {
        pixelFormat_ = "bgra";
    } else if (desc.ModeDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM) {
        pixelFormat_ = "rgba";
    } else {
        error = L"Formato de pantalla no soportado.";
        return false;
    }

    D3D11_TEXTURE2D_DESC td = {};
    td.Width = desc.ModeDesc.Width;
    td.Height = desc.ModeDesc.Height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = desc.ModeDesc.Format;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    hr = device_->CreateTexture2D(&td, nullptr, &staging_);
    if (FAILED(hr)) {
        error = L"No se pudo reservar la textura de captura.";
        return false;
    }

    SetRegion(0, 0, monWidth_, monHeight_);
    return true;
}

void ScreenCapture::SetRegion(int x, int y, int w, int h) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (w <= 0 || x + w > monWidth_) w = monWidth_ - x;
    if (h <= 0 || y + h > monHeight_) h = monHeight_ - y;
    w &= ~1;
    h &= ~1;
    regionX_ = x;
    regionY_ = y;
    regionW_ = w;
    regionH_ = h;
    outWidth_ = w;
    outHeight_ = h;
}

bool ScreenCapture::GrabFrame(std::vector<uint8_t>& out) {
    if (!duplication_) return false;

    ComPtr<IDXGIResource> resource;
    DXGI_OUTDUPL_FRAME_INFO info = {};
    HRESULT hr = duplication_->AcquireNextFrame(0, &info, &resource);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) return false;
    if (hr == DXGI_ERROR_ACCESS_LOST) {
        accessLost_ = true;
        return false;
    }
    if (FAILED(hr)) return false;

    ComPtr<ID3D11Texture2D> texture;
    resource.As(&texture);
    context_->CopyResource(staging_.Get(), texture.Get());

    bool copied = false;
    D3D11_MAPPED_SUBRESOURCE map = {};
    if (SUCCEEDED(context_->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &map))) {
        const auto* src = static_cast<const uint8_t*>(map.pData);
        const size_t rowBytes = static_cast<size_t>(regionW_) * 4;
        out.resize(rowBytes * regionH_);
        for (int y = 0; y < regionH_; ++y) {
            memcpy(out.data() + static_cast<size_t>(y) * rowBytes,
                   src + static_cast<size_t>(regionY_ + y) * map.RowPitch +
                       static_cast<size_t>(regionX_) * 4,
                   rowBytes);
        }
        context_->Unmap(staging_.Get(), 0);
        copied = true;
    }

    duplication_->ReleaseFrame();
    return copied;
}

bool ScreenCapture::Snapshot(std::vector<uint8_t>& frame) {
    // En una pantalla quieta no llegan frames nuevos: no tiene sentido esperar
    // dos segundos por miniatura.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
    std::vector<uint8_t> candidate;

    while (std::chrono::steady_clock::now() < deadline) {
        if (GrabFrame(candidate) && !IsBlackFrame(candidate)) {
            frame = std::move(candidate);
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    if (!candidate.empty()) {
        frame = std::move(candidate);
        return true;
    }
    return false;
}

void ScreenCapture::Run(std::atomic<bool>& running, std::atomic<bool>& paused, int fps,
                        bool drawCursorOn, const Sink& sink) {
    const size_t frameBytes = static_cast<size_t>(outWidth_) * outHeight_ * 4;
    std::vector<uint8_t> base(frameBytes);
    bool haveBase = false;

    // Superficie de dibujo para el cursor (DIB top-down de 32 bpp).
    HDC cursorDc = nullptr;
    HBITMAP cursorBitmap = nullptr;
    void* cursorBits = nullptr;
    if (drawCursorOn) {
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = outWidth_;
        bmi.bmiHeader.biHeight = -outHeight_;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        cursorDc = CreateCompatibleDC(nullptr);
        cursorBitmap = CreateDIBSection(cursorDc, &bmi, DIB_RGB_COLORS, &cursorBits, nullptr, 0);
        if (cursorBitmap) SelectObject(cursorDc, cursorBitmap);
    }

    CursorState cursor;

    auto cleanup = [&] {
        cursor.Reset();
        if (cursorBitmap) DeleteObject(cursorBitmap);
        if (cursorDc) DeleteDC(cursorDc);
    };

    // El primer frame tras DuplicateOutput suele salir en negro: se descarta.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (running && !haveBase) {
        if (GrabFrame(base) && !IsBlackFrame(base)) {
            haveBase = true;
        } else if (std::chrono::steady_clock::now() > deadline) {
            haveBase = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    if (!haveBase) {
        cleanup();
        return;
    }

    auto last = std::chrono::steady_clock::now();
    long long activeMs = 0;
    long long emitted = 0;
    RECT previousCursor = {};
    bool previousCursorValid = false;

    while (running) {
        const auto now = std::chrono::steady_clock::now();
        if (!paused) {
            activeMs += std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();
        }
        last = now;

        if (paused) {
            previousCursorValid = false;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        const long long due = activeMs * fps / 1000;
        if (emitted >= due) {
            // Se duerme hasta el siguiente frame en vez de sondear cada milisegundo.
            const long long nextMs = (emitted + 1) * 1000 / fps;
            const long long waitMs = nextMs - activeMs;
            std::this_thread::sleep_for(std::chrono::milliseconds(waitMs > 0 ? waitMs : 1));
            continue;
        }

        // Si la pantalla se desconecto, se para todo en vez de repetir el
        // ultimo frame indefinidamente.
        if (accessLost_) {
            running = false;
            break;
        }

        // Si la pantalla no cambio, se repite el ultimo frame.
        const bool newFrame = GrabFrame(base);

        if (accessLost_) {
            running = false;
            break;
        }

        CURSORINFO ci = { sizeof(ci) };
        const bool cursorVisible =
            cursorDc && GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING);

        bool ok;
        if (!cursorVisible) {
            previousCursorValid = false;
            ok = sink(base.data(), frameBytes);
        } else {
            if (newFrame || !previousCursorValid) {
                memcpy(cursorBits, base.data(), frameBytes);
            } else {
                // Pantalla quieta: solo hay que borrar el cursor anterior.
                CopyRect(base, cursorBits, previousCursor, outWidth_);
            }
            previousCursor = ClampRect(
                DrawCursor(cursorDc, cursor, ci.hCursor, originX_ + regionX_,
                           originY_ + regionY_),
                outWidth_, outHeight_);
            previousCursorValid = true;
            ok = sink(static_cast<const uint8_t*>(cursorBits), frameBytes);
        }
        if (!ok) break;
        ++emitted;
    }

    cleanup();
}
