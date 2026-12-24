// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sc {

struct Device {
    std::wstring name, id;
};

// The caller starts Media Foundation and initializes COM on the calling thread.
std::vector<Device> cameras();

class Camera {
public:
    explicit Camera(const std::wstring& id);
    ~Camera();

    // Latest top-down 1920 x 1080 BGRA image. False means no new frame yet.
    bool read(std::vector<uint8_t>& bgra);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace sc
