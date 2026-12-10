#include "window_capture.h"

#include <chrono>
#include <cstring>
#include <thread>
#include <wrl/wrappers/corewrappers.h>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;
using namespace ABI::Windows::Graphics::Capture;
using namespace ABI::Windows::Graphics::DirectX;

namespace {

// Copia el frame de la ventana al lienzo fijo. Si cambia de tamano, se escala
// con bordes negros.
void BlitFrame(std::vector<uint8_t>& canvas, int dw, int dh, const uint8_t* src, int sw, int sh,
               int pitch) {
    if (sw <= 0 || sh <= 0) return;

    if (sw == dw && sh == dh) {
        for (int y = 0; y < dh; ++y) {
            memcpy(canvas.data() + static_cast<size_t>(y) * dw * 4,
                   src + static_cast<size_t>(y) * pitch, static_cast<size_t>(dw) * 4);
        }
        return;
    }

    memset(canvas.data(), 0, canvas.size());
    const float scaleX = static_cast<float>(dw) / sw;
    const float scaleY = static_cast<float>(dh) / sh;
    const float scale = scaleX < scaleY ? scaleX : scaleY;
    int w = static_cast<int>(sw * scale) & ~1;
    int h = static_cast<int>(sh * scale) & ~1;
    if (w < 2) w = 2;
    if (h < 2) h = 2;
    const int ox = (dw - w) / 2;
    const int oy = (dh - h) / 2;

    for (int y = 0; y < h; ++y) {
        const int sy = static_cast<int>(static_cast<long long>(y) * sh / h);
        const uint8_t* srow = src + static_cast<size_t>(sy) * pitch;
        uint8_t* drow = canvas.data() + (static_cast<size_t>(oy + y) * dw + ox) * 4;
        for (int x = 0; x < w; ++x) {
            const int sx = static_cast<int>(static_cast<long long>(x) * sw / w);
            memcpy(drow + static_cast<size_t>(x) * 4, srow + static_cast<size_t>(sx) * 4, 4);
        }
    }
}

}  // namespace

std::vector<WindowInfo> WindowCapture::EnumerateWindows() {
    std::vector<WindowInfo> windows;

    EnumWindows(
        [](HWND hwnd, LPARAM param) -> BOOL {
            auto* list = reinterpret_cast<std::vector<WindowInfo>*>(param);
            if (!IsWindowVisible(hwnd)) return TRUE;
            if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
            if (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;

            wchar_t cls[64] = {};
            GetClassNameW(hwnd, cls, 64);
            if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
                wcscmp(cls, L"Shell_TrayWnd") == 0) {
                return TRUE;
            }

            wchar_t title[256] = {};
            if (GetWindowTextW(hwnd, title, 256) == 0) return TRUE;

            RECT rect = {};
            if (!GetWindowRect(hwnd, &rect)) return TRUE;
            if (rect.right - rect.left < 32 || rect.bottom - rect.top < 32) return TRUE;

            WindowInfo info;
            info.hwnd = hwnd;
            info.title = title;

            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (process) {
                wchar_t path[MAX_PATH] = {};
                DWORD size = MAX_PATH;
                if (QueryFullProcessImageNameW(process, 0, path, &size)) {
                    const std::wstring full = path;
                    const size_t pos = full.find_last_of(L"\\/");
                    info.process = pos == std::wstring::npos ? full : full.substr(pos + 1);
                }
                CloseHandle(process);
            }
            list->push_back(std::move(info));
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));

    return windows;
}

bool WindowCapture::Init(HWND target, std::wstring& error) {
    if (!target || !IsWindow(target)) {
        error = L"Esa ventana ya no existe.";
        return false;
    }
    hwnd_ = target;
    const HRESULT ro = RoInitialize(RO_INIT_MULTITHREADED);
    if (FAILED(ro) && ro != RPC_E_CHANGED_MODE) {
        error = L"No se pudo inicializar la captura de ventanas.";
        return false;
    }

    // Restos de una sesion anterior: la textura pertenece a otro dispositivo.
    staging_.Reset();
    frameWidth_ = 0;
    frameHeight_ = 0;

    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                   D3D11_SDK_VERSION, &device_, &level, &context_);
    if (FAILED(hr)) {
        error = L"No se pudo crear el dispositivo Direct3D 11.";
        return false;
    }

    ComPtr<IDXGIDevice> dxgiDevice;
    device_.As(&dxgiDevice);
    hr = CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.Get(), &rtDevice_);
    if (FAILED(hr)) {
        error = L"No se pudo preparar el dispositivo para la captura.";
        return false;
    }

    ComPtr<IGraphicsCaptureItemInterop> interop;
    hr = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureItem).Get(),
        IID_PPV_ARGS(&interop));
    if (FAILED(hr)) {
        error = L"Este Windows no permite capturar ventanas.";
        return false;
    }

    hr = interop->CreateForWindow(target, IID_PPV_ARGS(&item_));
    if (FAILED(hr)) {
        error = L"Windows no permite capturar esa ventana.";
        return false;
    }

    ABI::Windows::Graphics::SizeInt32 size = {};
    item_->get_Size(&size);
    if (size.Width <= 0 || size.Height <= 0) {
        error = L"La ventana no tiene un tamano valido.";
        return false;
    }

    width_ = size.Width & ~1;
    height_ = size.Height & ~1;
    canvas_.assign(static_cast<size_t>(width_) * height_ * 4, 0);

    ComPtr<IDirect3D11CaptureFramePoolStatics> statics;
    hr = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_Graphics_Capture_Direct3D11CaptureFramePool).Get(),
        IID_PPV_ARGS(&statics));
    if (FAILED(hr)) {
        error = L"No se pudo crear el bufer de captura.";
        return false;
    }

    hr = statics->Create(rtDevice_.Get(), DirectXPixelFormat_B8G8R8A8UIntNormalized, 2, size,
                         &pool_);
    if (FAILED(hr)) {
        error = L"No se pudo crear el bufer de captura.";
        return false;
    }
    frameWidth_ = size.Width;
    frameHeight_ = size.Height;

    hr = pool_->CreateCaptureSession(item_.Get(), &session_);
    if (FAILED(hr)) {
        error = L"No se pudo abrir la sesion de captura.";
        return false;
    }

    hr = session_->StartCapture();
    if (FAILED(hr)) {
        error = L"No se pudo empezar a capturar la ventana.";
        return false;
    }

    return true;
}

RECT WindowCapture::WindowScreenRect() const {
    RECT rect = {};
    if (hwnd_) GetWindowRect(hwnd_, &rect);
    return rect;
}

bool WindowCapture::CopyFrame(const ComPtr<IDirect3D11CaptureFrame>& frame) {
    ComPtr<ABI::Windows::Graphics::DirectX::Direct3D11::IDirect3DSurface> surface;
    if (FAILED(frame->get_Surface(&surface)) || !surface) return false;

    ComPtr<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access;
    if (FAILED(surface.As(&access)) || !access) return false;

    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(access->GetInterface(IID_PPV_ARGS(&texture))) || !texture) return false;

    D3D11_TEXTURE2D_DESC desc = {};
    texture->GetDesc(&desc);

    if (!staging_ || static_cast<int>(desc.Width) != frameWidth_ ||
        static_cast<int>(desc.Height) != frameHeight_) {
        D3D11_TEXTURE2D_DESC sd = desc;
        sd.Usage = D3D11_USAGE_STAGING;
        sd.BindFlags = 0;
        sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        sd.MiscFlags = 0;
        staging_.Reset();
        if (FAILED(device_->CreateTexture2D(&sd, nullptr, &staging_))) return false;
        frameWidth_ = static_cast<int>(desc.Width);
        frameHeight_ = static_cast<int>(desc.Height);
    }

    context_->CopyResource(staging_.Get(), texture.Get());

    D3D11_MAPPED_SUBRESOURCE map = {};
    if (FAILED(context_->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &map))) return false;

    BlitFrame(canvas_, width_, height_, static_cast<const uint8_t*>(map.pData), frameWidth_,
              frameHeight_, static_cast<int>(map.RowPitch));

    context_->Unmap(staging_.Get(), 0);
    return true;
}

void WindowCapture::Run(std::atomic<bool>& running, std::atomic<bool>& paused, int fps,
                        const Sink& sink) {
    if (!pool_ || !session_) return;

    // Este hilo usa objetos WinRT creados en el hilo de UI.
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    bool haveCanvas = false;
    auto last = std::chrono::steady_clock::now();
    auto lastSizeCheck = last;
    long long activeMs = 0;
    long long emitted = 0;

    while (running) {
        const auto now = std::chrono::steady_clock::now();
        if (!paused) {
            activeMs += std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();
        }
        last = now;

        if (!IsWindow(hwnd_)) {
            running = false;
            break;
        }

        if (paused) {
            // WGC pide consultar el bufer al menos dos veces por segundo; si no,
            // deja de entregar frames y al reanudar saldria una imagen congelada.
            ComPtr<IDirect3D11CaptureFrame> drop;
            if (!pool_) break;
            pool_->TryGetNextFrame(&drop);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        const long long due = activeMs * fps / 1000;
        if (emitted >= due) {
            const long long nextMs = (emitted + 1) * 1000 / fps;
            const long long waitMs = nextMs - activeMs;
            std::this_thread::sleep_for(std::chrono::milliseconds(waitMs > 0 ? waitMs : 1));
            continue;
        }

        // Se drena lo disponible y se usa el ultimo frame.
        ComPtr<IDirect3D11CaptureFrame> latest;
        for (int i = 0; i < 4; ++i) {
            ComPtr<IDirect3D11CaptureFrame> frame;
            if (FAILED(pool_->TryGetNextFrame(&frame)) || !frame) break;
            latest = frame;
        }
        if (latest) {
            if (CopyFrame(latest)) haveCanvas = true;
        }

        // Si la ventana cambio de tamano, se recrea el bufer (el lienzo no cambia).
        if (now - lastSizeCheck > std::chrono::seconds(1)) {
            lastSizeCheck = now;
            ABI::Windows::Graphics::SizeInt32 size = {};
            if (SUCCEEDED(item_->get_Size(&size)) && size.Width > 0 && size.Height > 0 &&
                (size.Width != frameWidth_ || size.Height != frameHeight_)) {
                ComPtr<IDirect3D11CaptureFramePoolStatics> statics;
                if (SUCCEEDED(RoGetActivationFactory(
                        HStringReference(
                            RuntimeClass_Windows_Graphics_Capture_Direct3D11CaptureFramePool)
                            .Get(),
                        IID_PPV_ARGS(&statics)))) {
                    pool_.Reset();
                    statics->Create(rtDevice_.Get(), DirectXPixelFormat_B8G8R8A8UIntNormalized, 2,
                                    size, &pool_);
                    if (pool_) pool_->CreateCaptureSession(item_.Get(), &session_);
                    if (session_) session_->StartCapture();
                }
            }
        }

        // Si la recreacion fallo, no hay bufer: se corta en vez de caer.
        if (!pool_ || !session_) {
            running = false;
            break;
        }

        if (!haveCanvas) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        if (!sink(canvas_.data(), canvas_.size())) break;
        ++emitted;
    }
}

