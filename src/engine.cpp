// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include "engine.h"
#include "matte.h"
#include <windows.h>
#include <objbase.h>
#include <filesystem>
#include <fstream>
#include <cmath>

using namespace std::chrono_literals;
namespace sc {
namespace {
std::string utf8(const std::wstring& value) {
    int length = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (!length) return {};
    std::string result(length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, result.data(), length, nullptr, nullptr);
    result.pop_back();
    return result;
}
Json clean(const Json& input) {
    auto mode = input.value("weather", "auto");
    if (mode != "snow" && mode != "rain" && mode != "off") mode = "auto";
    auto background = input.value("background", "poe2");
    if (background != "rochester" && background != "traveller" && background != "none") background = "poe2";
    return Json{
        {"background", background}, {"head", input.value("head",true)},
        {"mirror", input.value("mirror",false)}, {"lightning", input.value("lightning",true)},
        {"weather", mode}, {"zoom", std::clamp(input.value("zoom",100),100,200)},
        {"x", std::clamp(input.value("x",0),-50,50)},
        {"y", std::clamp(input.value("y",0),-50,50)},
        {"edge", std::clamp(input.value("edge",10),0,45)}
    };
}
constexpr auto dashboardFile = ".local/dashboard.txt";
constexpr auto brbFile = ".local/brb.json";
// Only web pages directly in the app folder.
bool isPage(const std::string& name, bool brb) {
    return isBreakScreen(name) == brb && name.ends_with(".html") && name.find_first_of("/\\:") == std::string::npos && std::filesystem::is_regular_file(name);
}
// Sample the unprocessed sensor image in memory. A dark lens and an empty
// but well-lit chair both produce an empty matte, but need different advice.
bool darkLens(const std::vector<uint8_t>& bgra) {
    if (bgra.size() != width * height * 4) return false;
    int lit = 0;
    for (int y=8; y<height; y+=16) {
        for (int x=8; x<width; x+=16) {
            auto p = bgra.data()+4*(y*width+x);
            if (p[0]+2*p[1]+p[2] > 100 && ++lit > 80) return false;
        }
    }
    return true;
}
}
Engine::Engine() : scene(clean(Json::object())) {
    if (std::ifstream in{".local/scene.json"}; in) {
        try { scene = clean(Json::parse(in)); } catch (const Json::exception&) {}
    }
    if (std::ifstream in{dashboardFile}; !std::getline(in, dashboard) || !isPage(dashboard, false)) dashboard.clear();
    brb = {{"screen",""}, {"ends",0}, {"seconds",0}};
    if (std::ifstream in{brbFile}; in) {
        // A break goes on while the app restarts.
        try {
            const auto saved = Json::parse(in);
            brb = {{"screen",saved.at("screen").get<std::string>()}, {"ends",saved.at("ends").get<int64_t>()},
                   {"seconds",saved.at("seconds").get<int>()}};
        } catch (const Json::exception&) {}
        if (!isPage(brb["screen"], true)) brb["screen"] = "";
    }
    thread = std::thread(&Engine::worker, this);
}
Engine::~Engine() {
    {
        std::lock_guard lock(mutex);
        exiting = true;
        clear();
    }
    thread.join();
}
void Engine::clear() {
    ++generation;
    ++sequence;
    live = false;
    image.reset();
    fps = 0;
    backend.clear();
    error.clear();
    notice.clear();
    changed.notify_all();
}
Json Engine::status() {
    std::lock_guard lock(mutex);
    auto shownBrb = brb;
    shownBrb["connected"] = Clock::now()-lastBrb < 2s;
    auto names = Json::array();
    for (auto& device : devices) names.push_back(utf8(device.name));
    return {{"cameras",names}, {"selected",selected}, {"scanning",rescan},
            {"active",live}, {"ready",image && Clock::now()-lastFrame < 1s},
            {"fps",fps}, {"backend",backend}, {"error",error}, {"notice",notice}, {"scene",scene},
            {"connected",Clock::now()-lastOutput < 2s},
            {"dashboard",dashboard}, {"dashboardConnected",Clock::now()-lastDashboard < 2s},
            {"brb",shownBrb}};
}
void Engine::command(const Json& data) {
    std::lock_guard lock(mutex);
    auto action = data.at("action").get<std::string>();
    if (action == "scene") {
        auto updated = clean(data.at("scene"));
        if (scene == updated) return;
        std::ofstream out(".local/scene.json", std::ios::trunc);
        if (!(out << updated.dump(2)).flush()) throw std::runtime_error("Cannot save settings.");
        scene = std::move(updated);
        ++sequence;
    } else if (action == "dashboard") {
        const auto file = data.at("file").get<std::string>();
        if (!isPage(file, false)) throw std::invalid_argument("No such dashboard.");
        if (dashboard == file) return;
        std::ofstream out(dashboardFile, std::ios::trunc);
        if (!(out << file).flush()) throw std::runtime_error("Cannot save the dashboard.");
        dashboard = file;
    } else if (action == "brb") {
        auto updated = brb;
        if (data.contains("file")) {
            updated["screen"] = data["file"].get<std::string>();
            if (!isPage(updated["screen"], true)) throw std::invalid_argument("No such BRB screen.");
        }
        if (data.contains("seconds")) {
            // Zero stops the timer.
            const auto seconds = data["seconds"].get<int64_t>();
            if (seconds < 0 || seconds > 180*60) throw std::invalid_argument("Choose a break of up to 180 minutes.");
            const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            updated["seconds"] = seconds;
            updated["ends"] = seconds ? now + seconds*1000 : 0;
        }
        std::ofstream out(brbFile, std::ios::trunc);
        if (!(out << updated.dump(2)).flush()) throw std::runtime_error("Cannot save the BRB screen.");
        brb = std::move(updated);
    } else if (action == "start") {
        const int index = data.at("camera").get<int>();
        if (index < 0 || index >= static_cast<int>(devices.size()) || rescan)
            throw std::invalid_argument("Select an available camera.");
        clear();
        selected = index;
        live = true;
    } else if (action == "stop") {
        clear();
    } else if (action == "refresh") {
        clear();
        rescan = true;
    } else throw std::invalid_argument("Unknown action.");
    changed.notify_all();
}
Frame Engine::next(uint64_t previous, bool output) {
    std::unique_lock lock(mutex);
    if (output) lastOutput = Clock::now();
    changed.wait_for(lock, 250ms, [&]{ return sequence != previous || exiting; });
    auto current = (Clock::now() - lastFrame < 1s) ? image : nullptr;
    return {sequence, scene, current};
}
Json Engine::follow(bool forBrb) {
    std::lock_guard lock(mutex);
    (forBrb ? lastBrb : lastDashboard) = Clock::now();
    if (!forBrb) return {{"page",dashboard}, {"ends",0}};
    return {{"page",brb["screen"]}, {"ends",brb["ends"]}};
}
void Engine::refresh() {
    auto found = cameras();
    std::lock_guard lock(mutex);
    devices = std::move(found);
    selected = 0;
    if (devices.empty()) error = "No cameras found. Connect your webcam and refresh the list.";
    rescan = false;
}
void Engine::worker() {
    const auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::unique_lock lock(mutex);
    while (!exiting) {
        changed.wait(lock, [&] { return exiting || live || rescan; });
        if (exiting) break;
        const auto run = generation;
        const auto scan = rescan;
        const auto id = scan ? L"" : devices.at(selected).id;
        lock.unlock();
        try {
            if (FAILED(hr)) throw std::runtime_error("Cannot initialize the camera thread.");
            if (scan) refresh(); else capture(id, run);
        } catch (const std::exception& e) {
            std::lock_guard guard(mutex);
            if (run == generation) {
                clear();
                rescan = false;
                error = e.what();
            }
        }
        lock.lock();
    }
    if (SUCCEEDED(hr)) CoUninitialize();
}
void Engine::capture(const std::wstring& id, uint64_t run) {
    Camera camera(id);
    std::vector<uint8_t> bgra;
    std::unique_ptr<Matte> matte;
    bool gpu = true;
    auto since = Clock::now();
    auto lastLight = since;
    auto lastFace = since;
    unsigned frames = 0;
    while (true) {
        bool headOnly;
        {
            std::lock_guard lock(mutex);
            if (generation != run) return;
            headOnly = scene["background"] == "none" && scene["head"];
        }
        if (!camera.read(bgra)) continue;
        if (!darkLens(bgra)) lastLight = Clock::now();
        std::string packet;
        try {
            if (!matte) matte = std::make_unique<Matte>(gpu);
            packet = matte->process(bgra, headOnly);
            if (!headOnly || matte->faceFound()) lastFace = Clock::now();
        } catch (const std::exception&) {
            if (!gpu) throw;
            // Some drivers accept session creation and fail on the first Run.
            // Rebuild on CPU. Never publish an unprocessed frame on failure.
            matte.reset();
            gpu = false;
            continue;
        }
        std::lock_guard lock(mutex);
        if (generation != run) return;
        backend = gpu ? "DirectML" : "CPU";
        lastFrame = Clock::now();
        notice = lastFrame-lastLight > 2s ?
            "The webcam image is very dark. Check the lens cover, privacy shutter and lighting." :
            lastFrame-lastFace > 2s ? "No face found yet, so your whole outline is showing. Look at the camera." : "";
        image = std::make_shared<std::string>(std::move(packet));
        ++sequence;
        if (!frames) since = lastFrame;
        ++frames;
        if (lastFrame - since >= 1s) {
            fps = std::round((frames - 1) / std::chrono::duration<double>(lastFrame - since).count() * 10) / 10;
            frames = 1;
            since = lastFrame;
        }
        changed.notify_all();
    }
}
}
