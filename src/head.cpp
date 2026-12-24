// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include "head.h"
#include "matte.h"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.FaceAnalysis.h>
#include <winrt/Windows.Storage.Streams.h>
#include <algorithm>
#include <cmath>
#include <optional>

namespace sc {
using namespace winrt::Windows::Graphics::Imaging;
using winrt::Windows::Media::FaceAnalysis::FaceDetector;
using winrt::Windows::Storage::Streams::Buffer;
namespace {
// All positions are in pixels of the 960 x 540 matte.
struct Point { float x, y; };
struct Face { Point center; float size; };
constexpr int step = 2, columns = maskWidth/step, rows = maskHeight/step;
}

struct Head::Impl {
    FaceDetector detector{nullptr};
    Buffer gray{columns * rows};
    unsigned frame = 0;
    bool found = false;
    float size = 0;       // Height of the face, from brow to chin.
    Point crown{};        // Top of the head in the outline.
    Point offset{};       // From there to the middle of the face.

    Impl() {
        gray.Length(columns * rows);
        // Some Windows editions leave the detector out. The whole person stays visible.
        try { if (FaceDetector::IsSupported()) detector = FaceDetector::CreateAsync().get(); }
        catch (const winrt::hresult_error&) {}
    }
    std::optional<Face> detect(const std::string& alpha, const std::vector<float>& rgb) {
        if (!detector) return {};
        // Blank out the room so that posters and screens cannot be mistaken for the streamer.
        auto out = gray.data();
        for (int y=0; y<maskHeight; y+=step) for (int x=0; x<maskWidth; x+=step) {
            const int i = y*maskWidth + x;
            const float light = .3f*rgb[i] + .59f*rgb[maskBytes+i] + .11f*rgb[2*maskBytes+i];
            const float cover = static_cast<uint8_t>(alpha[i]) / 255.f;
            *out++ = static_cast<uint8_t>(255.f * (light*cover + .5f*(1-cover)));
        }
        try {
            const auto bitmap = SoftwareBitmap::CreateCopyFromBuffer(gray, BitmapPixelFormat::Gray8, columns, rows);
            std::optional<Face> best;
            for (const auto& item : detector.DetectFacesAsync(bitmap).get()) {
                const auto box = item.FaceBox();
                const float tall = static_cast<float>(box.Height * step);
                if (!best || tall > best->size)
                    best = Face{{(box.X + box.Width/2.f)*step, (box.Y + box.Height/2.f)*step}, tall};
            }
            return best;
        } catch (const winrt::hresult_error&) { return {}; }
    }
    // The first solid row of the outline near the face, and the middle of the rows below it.
    std::optional<Point> top(const std::string& alpha, Point face) const {
        const int left = std::max(0, static_cast<int>(face.x - size)), right = std::min(maskWidth, static_cast<int>(face.x + size));
        const auto scan = [&](int y, float& sum) {
            int count = 0;
            for (int x=left; x<right; ++x) if (static_cast<uint8_t>(alpha[y*maskWidth+x]) > 127) { ++count; sum += x; }
            return count;
        };
        for (int y=0; y<maskHeight; ++y) {
            float sum = 0;
            if (scan(y, sum) < size/6) continue;
            int count = 0;
            sum = 0;
            for (int row=y; row<std::min<int>(maskHeight, y + static_cast<int>(size*.6f)); ++row) count += scan(row, sum);
            return Point{sum/count, static_cast<float>(y)};
        }
        return {};
    }
    bool isolate(std::string& alpha, const std::vector<float>& rgb) {
        const auto face = frame++ % 3 ? std::nullopt : detect(alpha, rgb);
        if (face) size = found ? size + .25f*(face->size - size) : face->size;
        else if (!found) return false;
        const Point near = face ? face->center : Point{crown.x + offset.x, crown.y + offset.y};
        if (const auto edge = top(alpha, near)) {
            // A raised hand can become the highest point. Wait for the detector to confirm big jumps.
            const bool jump = found && !face && std::hypot(edge->x - crown.x, edge->y - crown.y) > size*.3f;
            if (!jump) {
                const Point from = crown;
                crown = *edge;
                if (face) {
                    const Point target{face->center.x - crown.x, face->center.y - crown.y};
                    // Ease small corrections. Follow larger ones at once.
                    const bool settle = found && std::hypot(near.x - from.x - offset.x, near.y - from.y - offset.y) < size*.3f;
                    const float ease = settle ? .35f : 1.f;
                    offset = {offset.x + ease*(target.x - offset.x), offset.y + ease*(target.y - offset.y)};
                }
            }
        } else if (face) {
            crown = {face->center.x, face->center.y - size};
            offset = {0, size};
        }
        found = true;
        trim(alpha, {crown.x + offset.x, crown.y + offset.y});
        return true;
    }
    // Keep hair, ears and a headset. Round off just below the chin, inside the shoulders, with a soft edge.
    void trim(std::string& alpha, Point middle) const {
        const float above = size*1.45f, below = size*.68f;
        for (int y=0; y<maskHeight; ++y) {
            const float dy = (y - middle.y) / (y < middle.y ? above : below);
            const float side = size * (1.05f - .5f*std::clamp(dy, 0.f, 1.f));
            for (int x=0; x<maskWidth; ++x) {
                const float dx = (x - middle.x) / side, distance = std::sqrt(dx*dx + dy*dy);
                const float keep = std::clamp((1.f - distance) / .1f, 0.f, 1.f);
                auto& value = alpha[y*maskWidth + x];
                value = static_cast<char>(static_cast<uint8_t>(static_cast<uint8_t>(value) * keep * keep * (3 - 2*keep)));
            }
        }
    }
};
Head::Head() : impl_(std::make_unique<Impl>()) {}
Head::~Head() = default;
bool Head::isolate(std::string& alpha, const std::vector<float>& rgb) { return impl_->isolate(alpha, rgb); }
}
