// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include "matte.h"
#include "head.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <onnxruntime_cxx_api.h>
#include <dml_provider_factory.h>
#include <algorithm>
#include <array>
#include <stdexcept>

using Microsoft::WRL::ComPtr;
namespace sc {
namespace {
void check(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Windows Imaging could not encode a camera frame.");
}

class Encoder {
    ComPtr<IWICImagingFactory> factory;
    std::vector<BYTE> bgr = std::vector<BYTE>(width * height * 3);
    std::vector<BYTE> encoded = std::vector<BYTE>(width * height * 4);
public:
    Encoder() {
        check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
    }
    void append(std::string& packet, const BYTE* src) {
        // Discard the room before the JPEG encoder or any browser sees it.
        // Preserve colour at the soft boundary to avoid dark edge fringes.
        static_assert(width == maskWidth * 2 && height == maskHeight * 2);
        auto dst = bgr.data();
        for (int y = 0; y < height; ++y) {
            const auto mask = reinterpret_cast<const BYTE*>(packet.data()) + (y/2) * maskWidth;
            for (int x = 0; x < maskWidth; ++x, dst += 6, src += 8) {
                if (mask[x] <= 3) {
                    memset(dst, 0, 6);
                } else {
                    memcpy(dst, src, 3);
                    memcpy(dst+3, src+4, 3);
                }
            }
        }

        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        ComPtr<IPropertyBag2> props;
        check(factory->CreateStream(&stream));
        check(stream->InitializeFromMemory(encoded.data(), static_cast<DWORD>(encoded.size())));
        check(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder));
        check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
        check(encoder->CreateNewFrame(&frame, &props));
        PROPBAG2 option{};
        option.pstrName = const_cast<wchar_t*>(L"ImageQuality");
        VARIANT value{};
        value.vt = VT_R4;
        value.fltVal = 0.91f;
        check(props->Write(1, &option, &value));
        check(frame->Initialize(props.Get()));
        check(frame->SetSize(width, height));
        auto format = GUID_WICPixelFormat24bppBGR;
        check(frame->SetPixelFormat(&format));
        if (format != GUID_WICPixelFormat24bppBGR) throw std::runtime_error("Unsupported JPEG format.");
        check(frame->WritePixels(height, width * 3, static_cast<UINT>(bgr.size()), bgr.data()));
        check(frame->Commit());
        check(encoder->Commit());
        ULARGE_INTEGER pos{};
        check(stream->Seek({}, STREAM_SEEK_CUR, &pos));
        packet.append(reinterpret_cast<char*>(encoded.data()), pos.LowPart);
    }
};
}

struct Matte::Impl {
    Encoder jpeg;
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "OBS Live Dashboard"};
    Ort::MemoryInfo cpu{Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault)};
    Ort::Session session{nullptr};
    std::vector<float> rgb = std::vector<float>(3 * maskBytes);
    float zero = 0, ratio = 0.5f;
    std::vector<Ort::Value> inputs;
    std::unique_ptr<Head> head;
    bool faceFound = false;

    explicit Impl(bool gpu) {
        env.DisableTelemetryEvents();
        Ort::SessionOptions opts;
        opts.SetIntraOpNumThreads(4);
        opts.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
        opts.DisableMemPattern();
        opts.AddConfigEntry("session.intra_op.allow_spinning", "0");
        if (gpu) {
            const OrtDmlApi* api = nullptr;
            Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi(
                "DML", ORT_API_VERSION, reinterpret_cast<const void**>(&api)));
            OrtDmlDeviceOptions device{OrtDmlPerformancePreference::HighPerformance, OrtDmlDeviceFilter::Gpu};
            Ort::ThrowOnError(api->SessionOptionsAppendExecutionProvider_DML2(opts, &device));
        }
        session = Ort::Session(env, L"models\\rvm_mobilenetv3_fp32.onnx", opts);
        const int64_t shape[]{1,3,maskHeight,maskWidth}, init[]{1,1,1,1}, one[]{1};
        inputs.push_back(Ort::Value::CreateTensor<float>(cpu, rgb.data(), rgb.size(), shape, 4));
        for (int i=0; i<4; ++i)
            inputs.push_back(Ort::Value::CreateTensor<float>(cpu, &zero, 1, init, 4));
        inputs.push_back(Ort::Value::CreateTensor<float>(cpu, &ratio, 1, one, 1));
    }

    std::string process(const std::vector<uint8_t>& bgra, bool headOnly) {
        if (bgra.size() != width * height * 4) throw std::runtime_error("Unexpected webcam frame size.");
        // Average 2x2 BGRA samples into planar RGB. RVM refines at 960x540
        // with the recurrent network operating at 480x270.
        for (int y=0; y<maskHeight; ++y) {
            const auto a = bgra.data() + 2*y*width*4, b = a + width*4;
            for (int x=0; x<maskWidth; ++x) {
                for (int channel=0; channel<3; ++channel) {
                    const int i = x*8 + 2-channel;
                    rgb[channel*maskBytes + y*maskWidth+x] =
                        (a[i]+a[i+4]+b[i]+b[i+4]) * (1.0f/1020.f);
                }
            }
        }
        constexpr const char* in[]{"src","r1i","r2i","r3i","r4i","downsample_ratio"};
        constexpr const char* out[]{"pha","r1o","r2o","r3o","r4o"};
        auto result = session.Run(Ort::RunOptions{nullptr}, in, inputs.data(), inputs.size(), out, std::size(out));
        for (size_t i=1; i<result.size(); ++i) inputs[i] = std::move(result[i]);
        if (result[0].GetTensorTypeAndShapeInfo().GetElementCount() != maskBytes)
            throw std::runtime_error("The matting model returned an unexpected alpha size.");
        auto alpha = result[0].GetTensorData<float>();
        std::string packet(maskBytes, '\0');
        for (int i=0; i<maskBytes; ++i)
            packet[i] = static_cast<char>(static_cast<uint8_t>(std::clamp(alpha[i]*255.f + .5f, 0.f, 255.f)));
        // Trim before encoding, so that the body never leaves this process either.
        if (!headOnly) head.reset();
        else if (!head) head = std::make_unique<Head>();
        faceFound = head && head->isolate(packet, rgb);
        jpeg.append(packet, bgra.data());
        return packet;
    }
};
Matte::Matte(bool gpu) : impl_(std::make_unique<Impl>(gpu)) {}
Matte::~Matte() = default;
std::string Matte::process(const std::vector<uint8_t>& bgra, bool headOnly) { return impl_->process(bgra, headOnly); }
bool Matte::faceFound() const { return impl_->faceFound; }
}
