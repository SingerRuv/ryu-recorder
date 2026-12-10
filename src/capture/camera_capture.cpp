#include "camera_capture.h"

#include <cstring>

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

CameraCapture::~CameraCapture() {
    Destroy();
}

void CameraCapture::Destroy() {
    if (reader_) {
        reader_->Release();
        reader_ = nullptr;
    }
    if (mfStarted_) {
        MFShutdown();
        mfStarted_ = false;
    }
    width_ = height_ = stride_ = 0;
}

std::vector<CameraCapture::Device> CameraCapture::EnumerateDevices() {
    std::vector<Device> devices;
    if (FAILED(MFStartup(MF_VERSION))) return devices;

    IMFAttributes* attributes = nullptr;
    if (SUCCEEDED(MFCreateAttributes(&attributes, 1))) {
        attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                            MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);

        IMFActivate** sources = nullptr;
        UINT32 count = 0;
        if (SUCCEEDED(MFEnumDeviceSources(attributes, &sources, &count))) {
            for (UINT32 i = 0; i < count; ++i) {
                Device device;
                wchar_t* text = nullptr;
                UINT32 length = 0;
                if (SUCCEEDED(sources[i]->GetAllocatedString(
                        MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &text, &length)) &&
                    text) {
                    device.name = text;
                    CoTaskMemFree(text);
                }
                text = nullptr;
                if (SUCCEEDED(sources[i]->GetAllocatedString(
                        MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, &text,
                        &length)) &&
                    text) {
                    device.id = text;
                    CoTaskMemFree(text);
                }
                if (!device.id.empty()) devices.push_back(std::move(device));
                sources[i]->Release();
            }
            CoTaskMemFree(sources);
        }
        attributes->Release();
    }

    MFShutdown();
    return devices;
}

bool CameraCapture::Init(const std::wstring& deviceId, std::wstring& error) {
    Destroy();

    if (FAILED(MFStartup(MF_VERSION))) {
        error = L"No se pudo iniciar la captura de camara.";
        return false;
    }
    mfStarted_ = true;

    std::wstring id = deviceId;
    if (id.empty()) {
        const std::vector<Device> devices = EnumerateDevices();
        if (devices.empty()) {
            error = L"No hay ninguna camara conectada.";
            Destroy();
            return false;
        }
        id = devices.front().id;
    }

    IMFAttributes* attributes = nullptr;
    if (FAILED(MFCreateAttributes(&attributes, 2))) {
        error = L"No se pudo abrir la camara.";
        Destroy();
        return false;
    }
    attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                        MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    attributes->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, id.c_str());

    IMFMediaSource* source = nullptr;
    HRESULT hr = MFCreateDeviceSource(attributes, &source);
    attributes->Release();
    if (FAILED(hr) || !source) {
        error = L"No se pudo abrir la camara (puede estar ocupada o sin permiso).";
        Destroy();
        return false;
    }

    IMFAttributes* readerAttributes = nullptr;
    MFCreateAttributes(&readerAttributes, 1);
    if (readerAttributes) {
        readerAttributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    }
    hr = MFCreateSourceReaderFromMediaSource(source, readerAttributes, &reader_);
    if (readerAttributes) readerAttributes->Release();
    source->Release();
    if (FAILED(hr) || !reader_) {
        error = L"No se pudo abrir la camara.";
        Destroy();
        return false;
    }

    IMFMediaType* type = nullptr;
    MFCreateMediaType(&type);
    type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize(type, MF_MT_FRAME_SIZE, 640, 480);
    MFSetAttributeRatio(type, MF_MT_FRAME_RATE, 30, 1);
    hr = reader_->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, type);
    type->Release();
    if (FAILED(hr)) {
        error = L"La camara no entrega un formato compatible.";
        Destroy();
        return false;
    }

    IMFMediaType* current = nullptr;
    width_ = 640;
    height_ = 480;
    stride_ = width_ * 4;
    if (SUCCEEDED(reader_->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current)) &&
        current) {
        UINT32 width = 0;
        UINT32 height = 0;
        if (SUCCEEDED(MFGetAttributeSize(current, MF_MT_FRAME_SIZE, &width, &height)) &&
            width > 0 && height > 0) {
            width_ = static_cast<int>(width);
            height_ = static_cast<int>(height);
        }
        UINT32 stride = 0;
        if (SUCCEEDED(current->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))) {
            stride_ = static_cast<int>(stride);
        } else {
            stride_ = width_ * 4;
        }
        current->Release();
    }
    return true;
}

void CameraCapture::Run(std::atomic<bool>& running, const Sink& sink) {
    if (!reader_) return;

    // El hilo puede ser distinto del que creo la camara.
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    std::vector<uint8_t> frame;
    const int rowBytes = width_ * 4;
    const int srcStride = stride_ < 0 ? -stride_ : stride_;

    while (running) {
        DWORD streamIndex = 0;
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        IMFSample* sample = nullptr;
        const HRESULT hr = reader_->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                                               &streamIndex, &flags, &timestamp, &sample);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
            if (sample) sample->Release();
            break;
        }
        if (!sample) continue;

        IMFMediaBuffer* buffer = nullptr;
        if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && buffer) {
            BYTE* data = nullptr;
            DWORD maxLength = 0;
            DWORD length = 0;
            if (SUCCEEDED(buffer->Lock(&data, &maxLength, &length)) && data &&
                length >= static_cast<DWORD>(rowBytes) * height_) {
                frame.resize(static_cast<size_t>(rowBytes) * height_);
                for (int y = 0; y < height_; ++y) {
                    // RGB32 de Media Foundation viene de abajo arriba.
                    const int sourceY = stride_ < 0 ? (height_ - 1 - y) : y;
                    memcpy(frame.data() + static_cast<size_t>(y) * rowBytes,
                           data + static_cast<size_t>(sourceY) * srcStride, rowBytes);
                }
                buffer->Unlock();
                sink(frame.data(), width_, height_);
            }
            buffer->Release();
        }
        sample->Release();
    }

    CoUninitialize();
}
