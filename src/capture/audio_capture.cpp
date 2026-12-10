#include "audio_capture.h"

#include <chrono>
#include <functiondiscoverykeys_devpkey.h>
#include <vector>

std::vector<AudioCapture::Device> AudioCapture::EnumerateDevices(bool loopback) {
    std::vector<Device> devices;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator)))) {
        return devices;
    }

    IMMDeviceCollection* collection = nullptr;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(loopback ? eRender : eCapture,
                                                 DEVICE_STATE_ACTIVE, &collection))) {
        UINT count = 0;
        collection->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice* device = nullptr;
            if (FAILED(collection->Item(i, &device))) continue;

            std::wstring name = L"Dispositivo de audio";
            IPropertyStore* store = nullptr;
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store))) {
                PROPVARIANT value;
                PropVariantInit(&value);
                if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) &&
                    value.vt == VT_LPWSTR) {
                    name = value.pwszVal;
                }
                PropVariantClear(&value);
                store->Release();
            }

            LPWSTR id = nullptr;
            if (SUCCEEDED(device->GetId(&id)) && id) {
                devices.push_back({ id, name });
                CoTaskMemFree(id);
            }
            device->Release();
        }
        collection->Release();
    }
    enumerator->Release();
    return devices;
}

AudioCapture::~AudioCapture() {
    if (client_) client_->Stop();
    if (capture_) capture_->Release();
    if (client_) client_->Release();
}

bool AudioCapture::Init(const std::wstring& deviceId, bool loopback, std::wstring& error) {
    // Si ya habia una sesion, se cierra antes: si no, Activate y GetService
    // sobrescriben los punteros y el cliente anterior se queda vivo y filtrado.
    if (client_) client_->Stop();
    if (capture_) {
        capture_->Release();
        capture_ = nullptr;
    }
    if (client_) {
        client_->Release();
        client_ = nullptr;
    }

    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  IID_PPV_ARGS(&enumerator));
    if (FAILED(hr)) {
        error = L"No se pudo enumerar los dispositivos de audio.";
        return false;
    }

    IMMDevice* device = nullptr;
    const EDataFlow flow = loopback ? eRender : eCapture;
    if (deviceId.empty()) {
        hr = enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device);
    } else {
        hr = enumerator->GetDevice(deviceId.c_str(), &device);
        if (FAILED(hr)) {
            // El dispositivo guardado ya no existe: se usa el predeterminado.
            hr = enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device);
        }
    }
    enumerator->Release();
    if (FAILED(hr)) {
        error = L"No hay un dispositivo de salida de audio.";
        return false;
    }

    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                          reinterpret_cast<void**>(&client_));
    device->Release();
    if (FAILED(hr)) {
        error = L"No se pudo abrir el dispositivo de audio.";
        return false;
    }

    WAVEFORMATEX* format = nullptr;
    hr = client_->GetMixFormat(&format);
    if (FAILED(hr)) {
        error = L"No se pudo leer el formato de audio.";
        return false;
    }
    if (format->wBitsPerSample == 32) {
        isFloat_ = true;
    } else if (format->wBitsPerSample == 16) {
        isFloat_ = false;  // muchos micros entregan PCM de 16 bits
    } else {
        error = L"El dispositivo de audio usa un formato no soportado.";
        CoTaskMemFree(format);
        return false;
    }
    bytesPerSample_ = static_cast<int>(format->wBitsPerSample / 8);
    sampleRate_ = static_cast<int>(format->nSamplesPerSec);
    channels_ = static_cast<int>(format->nChannels);

    // Modo polling: con EVENTCALLBACK sin evento registrado, Start() falla.
    const DWORD streamFlags = loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0;
    hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, streamFlags,
                             10000000, 0, format, nullptr);
    CoTaskMemFree(format);
    if (FAILED(hr)) {
        error = L"No se pudo iniciar la captura del audio del sistema.";
        return false;
    }

    hr = client_->GetService(IID_PPV_ARGS(&capture_));
    if (FAILED(hr)) {
        error = L"No se pudo obtener el lector de audio.";
        return false;
    }

    hr = client_->Start();
    if (FAILED(hr)) {
        error = L"No se pudo arrancar el audio.";
        return false;
    }

    peak_ = 0.0f;
    return true;
}

void AudioCapture::Run(std::atomic<bool>& running, std::atomic<bool>& paused, const Sink& sink) {
    const size_t frameBytes = static_cast<size_t>(channels_) * 4;
    std::vector<uint8_t> pending;
    pending.reserve(131072);

    auto appendSilence = [&](long long frames) {
        if (frames > 0) pending.resize(pending.size() + static_cast<size_t>(frames) * frameBytes, 0);
    };

    // Anade muestras siempre en float32, convierta o no el dispositivo.
    auto appendFrames = [&](const uint8_t* data, UINT32 frames) {
        const size_t count = static_cast<size_t>(frames) * static_cast<size_t>(channels_);
        float local = peak_.load();
        if (isFloat_) {
            pending.insert(pending.end(), data, data + count * 4);
            const float* samples = reinterpret_cast<const float*>(data);
            for (size_t i = 0; i < count; ++i) {
                float value = samples[i];
                if (value < 0) value = -value;
                if (value > local) local = value;
            }
        } else {
            const int16_t* samples = reinterpret_cast<const int16_t*>(data);
            const size_t base = pending.size();
            pending.resize(base + count * 4);
            float* out = reinterpret_cast<float*>(pending.data() + base);
            for (size_t i = 0; i < count; ++i) {
                const float value = samples[i] / 32768.0f;
                out[i] = value;
                const float magnitude = value < 0 ? -value : value;
                if (magnitude > local) local = magnitude;
            }
        }
        peak_ = local;
    };

    UINT64 nextPosition = 0;
    bool havePosition = false;
    auto lastPacket = std::chrono::steady_clock::now();

    while (running) {
        bool gotPacket = false;

        // Se drena todo lo disponible en cada vuelta.
        for (int i = 0; i < 64; ++i) {
            UINT32 frames = 0;
            BYTE* data = nullptr;
            DWORD flags = 0;
            UINT64 position = 0;

            if (FAILED(capture_->GetBuffer(&data, &frames, &flags, &position, nullptr))) break;
            if (frames == 0) {
                capture_->ReleaseBuffer(0);
                break;
            }
            gotPacket = true;

            if (!paused) {
                // Huecos reales: la posicion del dispositivo salta cuando no
                // hubo audio. Se rellena exactamente esa diferencia.
                if (havePosition && position > nextPosition) {
                    const UINT64 gap = position - nextPosition;
                    if (gap < static_cast<UINT64>(sampleRate_) * 5) appendSilence(static_cast<long long>(gap));
                }

                if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                    appendSilence(frames);
                } else {
                    appendFrames(data, frames);
                }

                nextPosition = position + frames;
                havePosition = true;
            }

            capture_->ReleaseBuffer(frames);
        }

        const auto now = std::chrono::steady_clock::now();
        if (gotPacket) {
            lastPacket = now;
        } else if (paused) {
            lastPacket = now;
            havePosition = false;
        } else if (now - lastPacket > std::chrono::milliseconds(200)) {
            // Silencio de verdad: el dispositivo no entrega paquetes. Solo aqui
            // se rellena por reloj, nunca mientras el audio fluye.
            const auto elapsedUs =
                std::chrono::duration_cast<std::chrono::microseconds>(now - lastPacket).count();
            appendSilence(static_cast<long long>(elapsedUs * sampleRate_ / 1000000));
            lastPacket = now;
        }

        if (pending.size() >= 65536) {
            if (!sink(pending.data(), pending.size())) break;
            pending.clear();
        }

        Sleep(10);
    }

    if (!pending.empty()) sink(pending.data(), pending.size());
}
