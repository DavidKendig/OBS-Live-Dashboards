// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include "server.h"
#include <httplib.h>
#include "engine.h"
#include "matte.h"
#include "mcp.h"
#include "schedule.h"
#include <bcrypt.h>
#include <fstream>
#include <format>
#include <charconv>
#include <filesystem>

namespace sc {
using namespace std::chrono_literals;
using namespace httplib;
namespace {
constexpr auto host = "127.0.0.1:17863";
constexpr auto origin = "http://127.0.0.1:17863";
std::string token() {
    UCHAR bytes[16];
    if (BCryptGenRandom(nullptr, bytes, sizeof bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw std::runtime_error("Could not make a local source URL.");
    std::string result;
    for (auto c : bytes) result += std::format("{:02x}", c);
    return result;
}

// Keys persist so that OBS sources and AI assistants stay connected.
std::string storedKey(const std::string& name) {
    if (!std::filesystem::exists(name)) {
        auto value = token();
        std::ofstream file(name);
        if (!(file << value).flush()) throw std::runtime_error("Cannot write " + name + ".");
        return value;
    }
    std::string value;
    std::ifstream(name) >> value;
    if (value.size() != 32 || value.find_first_not_of("0123456789abcdef") != std::string::npos)
        throw std::runtime_error("Invalid " + name + ". Restore the original key, or delete the file and reconnect OBS or your AI assistant.");
    return value;
}
const char* mime(const std::string& extension) {
    static const std::map<std::string, const char*> types{
        {"html","text/html; charset=utf-8"}, {"js","text/javascript; charset=utf-8"},
        {"css","text/css; charset=utf-8"}, {"png","image/png"}, {"jpg","image/jpeg"},
        {"webp","image/webp"}, {"svg","image/svg+xml"}, {"woff2","font/woff2"}};
    return types.at(extension);
}
std::string programPath() {
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    const auto text = std::filesystem::path(path).u8string();
    return {text.begin(), text.end()};
}
std::string readAsset(const std::string& name) {
    std::ifstream file("web/" + name, std::ios::binary);
    if (!file) throw std::runtime_error("Missing web/" + name);
    return {std::istreambuf_iterator<char>(file), {}};
}
}

Json listDashboards() {
    auto list = Json::array();
    for (auto& entry : std::filesystem::directory_iterator(".")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".html") continue;
        const auto name = entry.path().filename().u8string();
        list.push_back({{"file", std::string(name.begin(), name.end())},
            {"brb", isBreakScreen(entry.path().filename().string())},
            {"scheduled", readText(entry.path()).find("stream-schedule.js") != std::string::npos}});
    }
    return list;
}

struct Server::Impl {
    Engine engine;
    std::string view = "/" + storedKey(".local/output.key") + "/";
    std::string admin = "/" + token() + "/";
    std::string assistant = "/" + storedKey(toolKeyFile) + "/";
    std::string version;
    httplib::Server http;
    std::thread listener;
    std::mutex scheduleMutex;
    std::atomic<bool> stopping = false;

    void asset(const std::string& url, const std::string& file, const char* type) {
        http.Get(url, [body=readAsset(file),type](const Request&, Response& res) {
            res.set_content(body, type);
        });
    }
    void schedule(const std::string& prefix) {
        http.Get(prefix+"StreamSchedule[.]txt", [this](const Request&, Response& res) {
            std::lock_guard lock(scheduleMutex);
            try { res.set_content(readText(scheduleFile), "text/plain; charset=utf-8"); }
            catch (const std::exception&) { res.status = 404; }
        });
    }
    // Commands must come from the desktop page itself.
    template<class Action> void command(const std::string& name, Action action) {
        http.Post(admin+name, [action](const Request& req, Response& res) {
            if (req.get_header_value("Origin") != origin || req.get_header_value("Content-Type") != "application/json") {
                res.status = 403;
                return;
            }
            try {
                action(Json::parse(req.body));
                res.status = 204;
            } catch (const std::exception&) { res.status = 400; }
        });
    }
    void stream(const std::string& prefix, bool obs) {
        http.Get(prefix+"frame", [this,obs](const Request& req, Response& res) {
            auto str = req.get_param_value("after");
            uint64_t after = 0;
            std::from_chars(str.data(), str.data()+str.size(), after);
            auto frame = engine.next(after, obs);
            res.set_header("X-Scene", frame.scene.dump());
            res.set_header("X-Sequence", std::to_string(frame.number));
            res.set_header("X-Version", version);
            if (!frame.image) res.status = 204;
            else if (frame.number == after) res.status = 304;
            else res.set_content(*frame.image, "application/octet-stream");
        });
    }
    Impl() {
        http.new_task_queue = [] {return new ThreadPool(10, 24);};
        http.set_keep_alive_max_count(3000);
        http.set_keep_alive_timeout(2);
        http.set_read_timeout(3);
        http.set_write_timeout(3);
        http.set_tcp_nodelay(true);
        http.set_payload_max_length(16384);
        const auto pages = view + "dashboards/";
        http.set_pre_routing_handler([this,pages](const Request& req, Response& res) {
            if (stopping) {
                // OBS polls without a pause, which would keep its connection and this
                // process alive after the window closes. A failed body drops the connection.
                res.status = 503;
                res.set_content_provider(1, "text/plain", [](size_t, size_t, DataSink&) { return false; });
                return httplib::Server::HandlerResponse::Handled;
            }
            res.set_header("Cache-Control", "no-store");
            res.set_header("Referrer-Policy", "no-referrer");
            res.set_header("Cross-Origin-Resource-Policy", "same-origin");
            res.set_header("X-Content-Type-Options", "nosniff");
            // Dashboards are standalone pages with inline code and web fonts or artwork.
            // The desktop app shows them in a preview frame.
            res.set_header("Content-Security-Policy", req.path.starts_with(pages) ?
                "default-src 'self'; frame-ancestors 'self'; script-src 'self' 'unsafe-inline'; "
                "style-src 'self' 'unsafe-inline' https:; font-src 'self' data: https:; "
                "img-src 'self' blob: data: https:; media-src 'self' blob: data:; object-src 'none'; base-uri 'none'" :
                "default-src 'self'; frame-ancestors 'none'; "
                "style-src 'self' 'unsafe-inline'; img-src 'self' blob: data:; object-src 'none'; base-uri 'none'");
            if (req.get_header_value("Host") != host ||
                (req.has_header("Origin") && req.get_header_value("Origin") != origin)) {
                res.status = 403;
                return httplib::Server::HandlerResponse::Handled;
            }
            return httplib::Server::HandlerResponse::Unhandled;
        });

        // Only the desktop session has the random control prefix. OBS has a separate
        // read-only URL. File access is limited to web pages and images directly in
        // the app folder, the schedule and the Music and assets folders.
        asset(view+"obs","output.html","text/html; charset=utf-8");
        asset(view+"dashboard","dashboard.html","text/html; charset=utf-8");
        asset(view+"brb","dashboard.html","text/html; charset=utf-8");
        asset(admin+"studio","studio.html","text/html; charset=utf-8");
        // Artwork is optional. Pages fall back to plain backgrounds without it.
        http.Get("/citadel[.]webp", [](const Request&, Response& res) {
            try { res.set_content(readText("assets/citadel.webp"), "image/webp"); }
            catch (const std::exception&) { res.status = 404; }
        });
        asset("/stream-schedule[.]js","../stream-schedule.js","text/javascript; charset=utf-8");
        asset("/brb-timer[.]js","../brb-timer.js","text/javascript; charset=utf-8");
        for (auto name : {"weather","render","studio","schedule","dashboard","brb","clock"})
            asset(std::string("/") + name + "[.]js", std::string(name)+".js", "text/javascript");
        for (auto name : {"stage","studio"})
            asset(std::string("/") + name + "[.]css", std::string(name)+".css","text/css");
        // Pages stay open in OBS while the app restarts. They reload after an update.
        std::string pageCode;
        for (auto name : {"output.html","stage.css","weather.js","render.js","dashboard.html","dashboard.js","clock.js","../brb-timer.js"})
            pageCode += readAsset(name);
        version = std::to_string(std::hash<std::string>{}(pageCode));
        stream(view, true);
        stream(admin, false);
        http.Get(view+"current", [this](const Request& req, Response& res) {
            // Answer at once. OBS shares six connections between its sources, and the camera needs one.
            auto current = engine.follow(req.get_param_value("feed") == "brb");
            current["version"] = version;
            res.set_content(current.dump(-1,' ',true,Json::error_handler_t::replace), "application/json");
        });
        schedule(pages);
        schedule(admin);
        http.Get(pages+R"(([\w -]+\.(html|js|css|png|jpg|webp|svg|woff2)))", [](const Request& req, Response& res) {
            try { res.set_content(readText(req.matches[1].str()), mime(req.matches[2].str())); }
            catch (const std::exception&) { res.status = 404; }
        });
        http.set_mount_point(pages+"Music", "Music");
        http.set_mount_point(pages+"assets", "assets");
        http.Get(admin+"dashboards", [](const Request&, Response& res) {
            res.set_content(listDashboards().dump(), "application/json");
        });
        http.Get(admin+"state", [this](const Request&, Response& res) {
            auto state = engine.status();
            state["url"] = origin + view + "obs";
            state["dashboardUrl"] = origin + view + "dashboard";
            state["brbUrl"] = origin + view + "brb";
            state["program"] = programPath();
            res.set_content(state.dump(-1,' ',true,Json::error_handler_t::replace), "application/json");
        });
        command("control", [this](const Json& data) { engine.command(data); });
        command("schedule", [this](const Json& data) {
            std::lock_guard lock(scheduleMutex);
            saveSchedule(data);
        });
        // The --mcp process reads its separate key from .local/mcp.key.
        http.Post(assistant+"tool", [this](const Request& req, Response& res) {
            std::string text;
            try {
                const auto call = Json::parse(req.body);
                text = callTool(engine, scheduleMutex, origin + view, call.at("name"), call.at("arguments"))
                    .dump(2,' ',false,Json::error_handler_t::replace);
            } catch (const std::exception& e) {
                res.status = 400;
                text = e.what();
            }
            res.set_content(text, "text/plain; charset=utf-8");
        });
        if (!http.bind_to_port("127.0.0.1", port))
            throw std::runtime_error("Local port 17863 is in use. Close StreamCamera or the other copy of OBS Live Dashboard.");
        listener = std::thread([this]{http.listen_after_bind();});
        http.wait_until_ready();
    }
    ~Impl() {
        stopping = true;
        http.stop();
        listener.join();
    }
};

Server::Server() : impl_(std::make_unique<Impl>()) {}
Server::~Server() = default;
std::wstring Server::studioUrl() const {
    std::string url = origin + impl_->admin + "studio";
    return {url.begin(),url.end()};
}

void Server::test(bool camera) {
    // Test both URL roles using the normal loopback API. Only metadata is logged.
    Client client("127.0.0.1",port);
    client.set_keep_alive(true);
    client.set_read_timeout(5);
    auto& app = *impl_;
    auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(message);
    };
    auto get = [&](const std::string& path, int expected=200) {
        auto res = client.Get(path);
        check(res && res->status == expected, "Unexpected HTTP response.");
        return res;
    };
    get(app.admin+"studio");
    get(app.view+"obs");
    get(app.view+"dashboard");
    get(app.view+"brb");
    get("/citadel.webp", std::filesystem::exists("assets/citadel.webp") ? 200 : 404);
    get(app.view+"state", 404);
    // Every dashboard loads with its schedule. Private files and controls do not.
    const auto pages = app.view + "dashboards/";
    const auto dashboards = Json::parse(get(app.admin+"dashboards")->body);
    check(!dashboards.empty(), "No dashboards found beside the app.");
    for (auto& page : dashboards) get(pages + page.at("file").get<std::string>());
    get(pages+"stream-schedule.js");
    get(pages+"StreamSchedule.txt");
    for (auto name : {"README.md", ".local/output.key", "Music/../.local/output.key", "..%2F.local%2Foutput.key", "missing.html"})
        get(pages+name, 404);
    auto rejected = client.Post(app.view+"schedule", {{"Origin",origin}}, "{}", "application/json");
    check(rejected && rejected->status == 404, "Viewer must not change the schedule.");
    rejected = client.Post(app.admin+"schedule", {{"Origin",origin}},
        R"({"Start":"tomorrow\"","Next":"","LiveMinutes":60})", "application/json");
    check(rejected && rejected->status == 400, "Invalid schedules must be refused.");
    // Assistants use their own key. Neither OBS nor web pages can run tools.
    auto tool = [&](const std::string& prefix, const Json& call, const Headers& headers = {}) {
        auto res = client.Post(prefix+"tool", headers, call.dump(), "application/json");
        check(bool(res), "No response to a tool call.");
        return res->status;
    };
    const Json status{{"name","get_status"}, {"arguments",Json::object()}};
    check(tool(app.assistant, status) == 200, "Assistant tools are unavailable.");
    check(tool(app.view, status) == 404, "Viewer must not run assistant tools.");
    check(tool(app.assistant, status, {{"Origin","https://example.com"}}) == 403, "Web pages must not run assistant tools.");
    check(tool(app.assistant, {{"name","adjust_camera"}, {"arguments",{{"x",51}}}}) == 400, "Out of range settings must be refused.");
    for (std::string feed : {"dashboard", "brb"})
        check(Json::parse(get(app.view+"current?feed="+feed)->body).contains("page"), "OBS cannot follow the app.");
    const auto readers = Json::parse(get(app.admin+"state")->body);
    check(readers.at("dashboardConnected") && readers.at("brb").at("connected"), "OBS readers did not register.");
    std::vector<Json> invalid{{{"action","brb"}, {"seconds",-1}}, {{"action","brb"}, {"seconds",10801}}};
    for (auto file : {"missing.html", "BRBmissing.html", "README.md", "../index.html", "web/studio.html"})
        for (auto action : {"dashboard", "brb"}) invalid.push_back({{"action",action}, {"file",file}});
    // Each tab only takes its own pages.
    for (auto& page : dashboards)
        invalid.push_back({{"action",page.at("brb") ? "dashboard" : "brb"}, {"file",page.at("file")}});
    for (auto& data : invalid) {
        rejected = client.Post(app.admin+"control", {{"Origin",origin}}, data.dump(), "application/json");
        check(rejected && rejected->status == 400, "Invalid pages and timers must be refused.");
    }
    auto denied = client.Post(app.view+"control", {{"Origin",origin}}, "{}", "application/json");
    check(denied && denied->status == 404, "Viewer must not have camera controls.");
    denied = client.Post(app.admin+"control", "{}", "application/json");
    check(denied && denied->status == 403, "Control requests must be same-origin.");
    get(app.view+"frame", 204);
    auto state = [&]{ return Json::parse(get(app.admin+"state")->body); };
    auto s = state();
    for (int i=0; i<100 && s.at("scanning"); ++i) {
        std::this_thread::sleep_for(50ms);
        s = state();
    }
    check(s.at("connected"), "Output reader did not register.");
    std::ofstream log(".local/test.txt", std::ios::app);
    log << "HTTP checks passed. Dashboards: " << dashboards.size() << ". Devices: " << s.at("cameras") << std::endl;
    if (!camera) {
        std::vector<uint8_t> pixels(width*height*4,128);
        for (bool gpu : {true, false}) {
            try {
                Matte matte(gpu);
                for (int i=0; i<3; ++i) {
                    auto packet = matte.process(pixels, i > 0);
                    check(packet.size()>maskBytes && packet.substr(maskBytes,2)=="\xff\xd8", "JPEG encoding failed.");
                }
                log << (gpu ? "DirectML" : "CPU") << " and recurrent model passed." << std::endl;
            } catch (const std::exception& e) {
                if (!gpu) throw;
                log << "DirectML unavailable. Checking CPU fallback. " << e.what() << std::endl;
            }
        }
        return;
    }
    check(!s.at("cameras").empty(),"No webcam found.");
    auto post = [&](const Json& data) {
        auto r = client.Post(app.admin+"control", {{"Origin",origin}}, data.dump(), "application/json");
        check(r && r->status==204, "Desktop command failed.");
    };
    post({{"action","start"},{"camera",0}});
    std::string seq = "0";
    int count = 0;
    using clock = std::chrono::steady_clock;
    auto start = clock::now(), first = start;
    while (clock::now()-start < 24s && count<120) {
        auto r = client.Get(app.view+"frame?after="+seq);
        check(bool(r),"No response from source.");
        seq = r->get_header_value("X-Sequence");
        if (r->status == 200) {
            auto& body = r->body;
            check(body.size()>maskBytes+2 && body.substr(maskBytes,2)=="\xff\xd8" &&
                  body.substr(body.size()-2)=="\xff\xd9","Invalid video payload.");
            if (!count++) first = clock::now();
        } else {
            auto error = state().value("error","");
            if (!error.empty()) throw std::runtime_error(error);
        }
    }
    const auto seconds = std::chrono::duration<double>(clock::now()-first).count();
    s = state();
    post({{"action","stop"}});
    get(app.view+"frame",204);
    check(count>10, "Insufficient camera frames received.");
    if (auto notice = s.value("notice",""); !notice.empty()) log << notice << std::endl;
    log << s.value("backend","") << ", " << count << " frames, " << (count-1)/seconds
        << " fps at 1920x1080. Camera stopped and output cleared." << std::endl;
}
}
