// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sc {
// Frame payload = one 8-bit alpha plane followed by the masked 1080p JPEG.
inline constexpr int width = 1920, height = 1080;
inline constexpr int maskWidth = 960, maskHeight = 540;
inline constexpr int maskBytes = maskWidth * maskHeight;

class Matte {
public:
    explicit Matte(bool gpu);
    ~Matte();
    std::string process(const std::vector<uint8_t>& bgra);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
