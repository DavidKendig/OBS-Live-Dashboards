// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <memory>
#include <string>
#include <vector>

namespace sc {
// Follows the streamer's head. The Windows face detector supplies its size and
// position, and the outline from the matte carries it through frames without a
// detection, such as a glance at a second monitor.
class Head {
public:
    Head();
    ~Head();
    // Clears the alpha plane outside the head. Until a face has been seen, this
    // leaves the plane alone and returns false. The colour planes hold RGB from 0 to 1.
    bool isolate(std::string& alpha, const std::vector<float>& rgb);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
