// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "camera.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <json.hpp>

namespace sc {
using Json = nlohmann::json;
struct Frame {
    uint64_t number;
    Json scene;
    std::shared_ptr<const std::string> image;
};

// Only the capture thread owns an active camera and recurrent model state.
// Readers share a single, replaceable latest frame. Slow readers skip frames.
class Engine {
public:
    Engine();
    ~Engine();
    Json status();
    void command(const Json& request);
    Frame next(uint64_t previous, bool output);
private:
    using Clock = std::chrono::steady_clock;
    void worker();
    void capture(const std::wstring& id, uint64_t run);
    void refresh();
    void clear();
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<Device> devices;
    int selected = 0;
    bool live = false, exiting = false, rescan = true;
    uint64_t generation = 0, sequence = 1;
    Clock::time_point lastOutput{}, lastFrame{};
    double fps = 0;
    std::string error, notice, backend;
    Json scene;
    std::shared_ptr<const std::string> image;
    std::thread thread;
};
}
