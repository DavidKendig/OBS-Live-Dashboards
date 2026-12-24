// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include "camera.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cwctype>
#include <format>
#include <mutex>
#include <stdexcept>

namespace sc {
namespace {
using Microsoft::WRL::ComPtr;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr DWORD video = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
constexpr UINT32 width = 1920, height = 1080, pitch = width * 4;

void check(HRESULT hr, const char* action) {
    if (hr == E_ACCESSDENIED)
        throw std::runtime_error(std::string(action) + ". Access denied. Allow desktop apps under Windows Settings > Privacy & security > Camera.");
    if (FAILED(hr))
        throw std::runtime_error(std::format("{} (0x{:08X}). Check the webcam and close other camera apps.",
                                             action, static_cast<DWORD>(hr)));
}

ComPtr<IMFAttributes> captureAttributes() {
    ComPtr<IMFAttributes> attrs;
    check(MFCreateAttributes(&attrs, 2), "Cannot create camera settings");
    check(attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID),
          "Cannot select video capture");
    return attrs;
}

std::wstring attribute(IMFAttributes* attrs, REFGUID key) {
    WCHAR* value = nullptr;
    UINT32 size = 0;
    if (FAILED(attrs->GetAllocatedString(key, &value, &size))) return {};
    std::unique_ptr<WCHAR, decltype(&CoTaskMemFree)> freeValue(value, CoTaskMemFree);
    return {value, size};
}

int preference(const Device& device) {
    auto name = device.name;
    std::transform(name.begin(), name.end(), name.begin(), std::towlower);
    if (name.find(L"virtual") != name.npos || name.find(L"obs") != name.npos) return 3;
    if (name.find(L"nexigo") != name.npos) return 0;
    if (name.find(L"c920") != name.npos) return 1;
    return 2;
}

// Choose a sensor mode before asking the reader to convert to BGRA. Otherwise
// some drivers start in their default low-resolution or low-frame-rate mode.
LONG configure(IMFSourceReader* reader) {
    ComPtr<IMFMediaType> best;
    double bestScore = 1e9;
    for (DWORD index = 0;; ++index) {
        ComPtr<IMFMediaType> type;
        HRESULT hr = reader->GetNativeMediaType(video, index, &type);
        if (hr == MF_E_NO_MORE_TYPES) break;
        check(hr, "Cannot read camera formats");
        UINT32 w, h, num, den;
        GUID subtype;
        if (FAILED(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &w, &h)) || !w || !h ||
            FAILED(MFGetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, &num, &den)) || !den ||
            FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype))) continue;
        double fps = double(num) / den;
        double score = std::abs(double(h) - height) + std::abs(double(w) - width)
                     + 5000 * std::abs(double(w) / h - double(width) / height)
                     + std::abs(fps - 30) * (fps < 30 ? 100 : 10)
                     + (subtype == MFVideoFormat_NV12 ? 0 : 1);
        if (score < bestScore) {
            best = type;
            bestScore = score;
        }
    }
    if (!best) throw std::runtime_error("No supported webcam video mode. Try another camera.");
    check(reader->SetCurrentMediaType(video, nullptr, best.Get()), "Cannot select camera format");
    ComPtr<IMFMediaType> rgb;
    check(MFCreateMediaType(&rgb), "Cannot create video format");
    check(rgb->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Cannot select video");
    check(rgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32), "Cannot select RGB pixels");
    check(MFSetAttributeSize(rgb.Get(), MF_MT_FRAME_SIZE, width, height), "Cannot set video size");
    check(reader->SetCurrentMediaType(video, nullptr, rgb.Get()), "Cannot convert webcam video to 1080p");
    ComPtr<IMFMediaType> output;
    check(reader->GetCurrentMediaType(video, &output), "Cannot check camera output");
    UINT32 w, h;
    check(MFGetAttributeSize(output.Get(), MF_MT_FRAME_SIZE, &w, &h), "Cannot check camera size");
    if (w != width || h != height) throw std::runtime_error("Camera did not negotiate 1080p.");
    UINT32 stride;
    if (FAILED(output->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))) return -static_cast<LONG>(pitch);
    return static_cast<LONG>(stride);
}

// Keep only the newest sample, even when inference is slower than the camera.
struct Receiver final : Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IMFSourceReaderCallback> {
    std::mutex mutex;
    std::condition_variable ready;
    IMFSourceReader* reader = nullptr; // Borrowed under mutex until Camera teardown.
    ComPtr<IMFSample> latest;
    HRESULT status = S_OK;

    HRESULT request() {
        return reader->ReadSample(video, 0, nullptr, nullptr, nullptr, nullptr);
    }

    HRESULT STDMETHODCALLTYPE OnReadSample(HRESULT hr, DWORD, DWORD flags, LONGLONG, IMFSample* sample) override {
        std::lock_guard guard(mutex);
        if (!reader) return S_OK;
        status = hr;
        if (SUCCEEDED(hr) && (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)))
            status = E_FAIL;
        if (SUCCEEDED(status)) {
            if (sample) latest = sample;
            status = request();
        }
        ready.notify_one();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnFlush(DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnEvent(DWORD, IMFMediaEvent*) override { return S_OK; }
};

void copyFrame(IMFSample* sample, LONG stride, std::vector<uint8_t>& bgra) {
    bgra.resize(size_t(pitch) * height);
    ComPtr<IMFMediaBuffer> buffer;
    check(sample->ConvertToContiguousBuffer(&buffer), "Cannot read video pixels");
    ComPtr<IMF2DBuffer> surface;
    BYTE* top;
    DWORD length;
    if (SUCCEEDED(buffer.As(&surface))) {
        // Lock2D always returns the top scanline, even for bottom-up RGB buffers.
        check(surface->GetContiguousLength(&length), "Cannot check video surface size");
        if (length < bgra.size()) throw std::runtime_error("Camera changed resolution. Restart capture.");
        check(surface->Lock2D(&top, &stride), "Cannot lock video surface");
        if (std::abs(int64_t(stride)) < pitch) {
            surface->Unlock2D();
            throw std::runtime_error("Camera changed pixel format. Restart capture.");
        }
    } else {
        check(buffer->Lock(&top, nullptr, &length), "Cannot lock video buffer");
        if (std::abs(int64_t(stride)) < pitch || std::abs(int64_t(stride)) * (height - 1) + pitch > length) {
            buffer->Unlock();
            throw std::runtime_error("Incomplete camera frame. Reconnect the webcam.");
        }
        if (stride < 0) top -= int64_t(stride) * (height - 1);
    }
    for (UINT32 y = 0; y < height; ++y) {
        const auto* src = reinterpret_cast<const uint32_t*>(top + int64_t(y) * stride);
        auto* dst = reinterpret_cast<uint32_t*>(bgra.data() + y * pitch);
        for (UINT32 x = 0; x < width; ++x) dst[x] = src[x] | 0xff000000u;
    }
    if (surface) surface->Unlock2D();
    else buffer->Unlock();
}
} // namespace

std::vector<Device> cameras() {
    struct Devices {
        IMFActivate** items = nullptr;
        UINT32 count = 0;
        ~Devices() {
            for (UINT32 i = 0; i < count; ++i) items[i]->Release();
            CoTaskMemFree(items);
        }
    } list;
    auto attrs = captureAttributes();
    check(MFEnumDeviceSources(attrs.Get(), &list.items, &list.count), "Cannot list webcams");
    std::vector<Device> result;
    for (UINT32 i = 0; i < list.count; ++i) {
        auto name = attribute(list.items[i], MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME);
        auto id = attribute(list.items[i], MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK);
        if (!id.empty()) result.push_back({name.empty() ? L"Webcam" : name, id});
    }
    std::stable_sort(result.begin(), result.end(), [](const Device& a, const Device& b) {
        return preference(a) < preference(b);
    });
    return result;
}

struct Camera::Impl {
    ComPtr<IMFMediaSource> source;
    ComPtr<IMFSourceReader> reader;
    ComPtr<Receiver> receiver = Microsoft::WRL::Make<Receiver>();
    LONG stride = 0;
    Clock::time_point last;

    ~Impl() {
        if (receiver) {
            std::lock_guard guard(receiver->mutex);
            receiver->reader = nullptr;
            receiver->latest.Reset();
        }
        if (reader) reader->Flush(video);
        reader.Reset();
        if (source) source->Shutdown();
    }
};

Camera::Camera(const std::wstring& id) : impl_(std::make_unique<Impl>()) {
    auto attrs = captureAttributes();
    check(attrs->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, id.c_str()),
          "Cannot select webcam");
    check(MFCreateDeviceSource(attrs.Get(), impl_->source.GetAddressOf()), "Cannot open webcam");
    ComPtr<IMFAttributes> options;
    check(MFCreateAttributes(&options, 3), "Cannot create reader settings");
    check(options->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE), "Cannot enable video conversion");
    check(options->SetUINT32(MF_LOW_LATENCY, TRUE), "Cannot enable low latency");
    check(options->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK, impl_->receiver.Get()), "Cannot set camera callback");
    check(MFCreateSourceReaderFromMediaSource(impl_->source.Get(), options.Get(), &impl_->reader),
          "Cannot start camera reader");
    impl_->stride = configure(impl_->reader.Get());
    impl_->last = Clock::now();
    std::lock_guard guard(impl_->receiver->mutex);
    impl_->receiver->reader = impl_->reader.Get();
    check(impl_->receiver->request(), "Cannot start camera stream");
}

Camera::~Camera() = default;

bool Camera::read(std::vector<uint8_t>& bgra) {
    auto& rx = *impl_->receiver.Get();
    std::unique_lock lock(rx.mutex);
    if (!rx.ready.wait_for(lock, 100ms, [&] { return rx.latest || FAILED(rx.status); })) {
        if (Clock::now() - impl_->last > 6s)
            throw std::runtime_error("Webcam stopped sending frames. Reconnect the webcam and try again.");
        return false;
    }
    check(rx.status, "Lost the camera stream");
    auto sample = std::move(rx.latest);
    lock.unlock();
    impl_->last = Clock::now();
    copyFrame(sample.Get(), impl_->stride, bgra);
    return true;
}

} // namespace sc
