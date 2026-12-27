// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include <httplib.h>
#include "mcp.h"
#include "schedule.h"
#include "server.h"
#include <windows.h>
#include <format>
#include <fstream>
#include <regex>

namespace sc {
using namespace std::chrono_literals;
namespace {
const Json& tools() {
    static const Json list = [] {
        const auto object = [](Json properties, Json required = Json::array()) {
            return Json{{"type","object"}, {"properties",std::move(properties)},
                        {"required",std::move(required)}, {"additionalProperties",false}};
        };
        const auto range = [](int low, int high, const char* text) {
            return Json{{"type","integer"}, {"minimum",low}, {"maximum",high}, {"description",text}};
        };
        const auto tool = [](const char* name, const char* title, const char* text, Json input, bool readOnly) {
            return Json{{"name",name}, {"title",title}, {"description",text}, {"inputSchema",std::move(input)},
                {"annotations",{{"readOnlyHint",readOnly}, {"destructiveHint",false},
                                {"idempotentHint",true}, {"openWorldHint",false}}}};
        };
        const Json none = object(Json::object());
        const Json flag{{"type","boolean"}};
        Json mirror = flag, lightning = flag, head = flag;
        mirror["description"] = "Mirror the person.";
        lightning["description"] = "Occasional lightning in the Path of Exile 2 backdrop.";
        head["description"] = "With the none background, show only the head instead of the whole person.";
        return Json::array({
            tool("get_status", "Get status", "Read the stream schedule and its current phase, the break timer, plus the webcam state, "
                 "available cameras and picture adjustments.", none, true),
            tool("list_dashboards", "List dashboards", "List the pre/post stream dashboards, the selected one and the URLs to paste "
                 "into an OBS Browser source (1920x1080, Local file unchecked). dashboard_url follows the selected dashboard. "
                 "The url of a listed dashboard always shows that one. Also returns the be right back screens and the camera feed URL. The URLs are private to this PC.",
                 none, true),
            tool("select_dashboard", "Select dashboard", "Pick the pre/post stream dashboard. OBS sources that use dashboard_url "
                 "switch to it right away, which can be on air.", object({
                {"file", {{"type","string"}, {"description","File name from list_dashboards."}}}
            }, {"file"}), false),
            tool("set_schedule", "Set schedule", "Replace the schedule shared by every countdown dashboard. Dashboards open in OBS "
                 "update within seconds. They count down to the current stream, show it as live for its length, "
                 "then switch to post-stream and count down to the next one.", object({
                {"current_stream", {{"type","string"}, {"description","Start of the current stream in US Eastern time, YYYY-MM-DDTHH:MM (24-hour)."}}},
                {"next_stream", {{"type","string"}, {"description","Start of the following stream in the same form. Use an empty string if it is still to be announced."}}},
                {"length_minutes", {{"type","integer"}, {"minimum",15}, {"maximum",720}, {"multipleOf",15},
                    {"description","How long the current stream lasts before post-stream mode, in 15-minute steps."}}}
            }, {"current_stream","next_stream","length_minutes"}), false),
            tool("start_break", "Start break", "Start the countdown on the be right back screen. OBS sources that use brb_url "
                 "show it right away. This replaces a running break timer.", object({
                {"minutes", range(1,180,"Length of the break in minutes.")},
                {"screen", {{"type","string"}, {"description","File name of a be right back screen from list_dashboards. Defaults to the selected one."}}}
            }, {"minutes"}), false),
            tool("stop_break", "Stop break", "Stop the break timer. The be right back screen stays without a countdown.", none, false),
            tool("start_camera", "Start camera", "Turn on the physical webcam and send it to OBS with the background removed. "
                 "Only use this when the user asks for the camera.", object({
                {"camera", {{"type","string"}, {"description","All or part of a camera name from get_status. Defaults to the selected camera."}}}
            }), false),
            tool("stop_camera", "Stop camera", "Turn off the webcam and remove the person from the OBS output.", none, false),
            tool("refresh_cameras", "Refresh cameras", "Look for connected webcams again. This stops an active camera.", none, false),
            tool("adjust_camera", "Adjust camera", "Change the picture and what is behind the person. Omitted settings stay as they are.", object({
                {"x", range(-50,50,"Horizontal position of the person in percent. Negative is left, 0 is centered.")},
                {"y", range(-50,50,"Vertical position of the person in percent. Negative is down, 0 is centered.")},
                {"zoom", range(100,200,"Size of the person in percent.")},
                {"edge", range(0,45,"Edge cleanup. Higher removes more faint areas around the person.")},
                {"background", {{"type","string"}, {"enum",{"poe2","rochester","traveller","none"}},
                    {"description","Choose Path of Exile 2, Twitch Rochester Skyline, Traveller, "
                     "or none for a transparent feed that shows only the person over other OBS sources."}}},
                {"head", head}, {"mirror", mirror}, {"lightning", lightning},
                {"weather", {{"type","string"}, {"enum",{"auto","rain","snow","off"}},
                    {"description","Weather in the Path of Exile 2 backdrop. Auto is seasonal and off is a still image."}}}
            }), false)
        });
    }();
    return list;
}
const Json* findTool(const std::string& name) {
    for (auto& tool : tools()) if (tool.at("name") == name) return &tool;
    return nullptr;
}

// Covers the parts of JSON Schema used above.
void validate(const Json& schema, const Json& input) {
    const auto fail = [](const std::string& message) { throw std::invalid_argument(message); };
    if (!input.is_object()) fail("Arguments must be an object.");
    for (auto& name : schema.at("required"))
        if (!input.contains(name.get<std::string>())) fail("Missing " + name.get<std::string>() + ".");
    for (auto& [name, value] : input.items()) {
        if (!schema.at("properties").contains(name)) fail("Unknown setting " + name + ".");
        const auto& rule = schema.at("properties").at(name);
        const auto type = rule.at("type").get<std::string>();
        if (type == "string" ? !value.is_string() : type == "boolean" ? !value.is_boolean() : !value.is_number_integer())
            fail(name + " must be of type " + type + ".");
        if (rule.contains("enum") && std::find(rule["enum"].begin(), rule["enum"].end(), value) == rule["enum"].end())
            fail(name + " must be one of " + rule["enum"].dump() + ".");
        if (rule.contains("minimum") && (value < rule["minimum"] || value > rule["maximum"]))
            fail(std::format("{} must be from {} to {}.", name, rule["minimum"].dump(), rule["maximum"].dump()));
        if (rule.contains("multipleOf") && value.get<int64_t>() % rule["multipleOf"].get<int64_t>())
            fail(name + " must be a multiple of " + rule["multipleOf"].dump() + ".");
    }
}

// 2026-12-24T19:45 to the schedule file's 2026-12-24 7:45 PM.
std::string fileTime(const std::string& text) {
    static const std::regex form(R"((\d{4}-\d{2}-\d{2})[T ](\d{2}):(\d{2})(?::00)?)");
    std::smatch match;
    if (!std::regex_match(text, match, form) || match[2] > "23")
        throw std::invalid_argument("Write times as YYYY-MM-DDTHH:MM in US Eastern time, without an offset.");
    const int hour = std::stoi(match[2].str());
    return std::format("{} {}:{} {}", match[1].str(), hour % 12 ? hour % 12 : 12, match[3].str(), hour < 12 ? "AM" : "PM");
}
Json describeSchedule() {
    const auto settings = readSchedule();
    const auto phase = schedulePhase(settings);
    return {{"current_stream",settings["Start"]}, {"next_stream",settings["Next"]},
            {"length_minutes",settings["LiveMinutes"]}, {"time_zone","America/New_York"},
            {"phase", phase.empty() ? Json("unknown: the schedule has no dates or needs correcting") : Json(phase)}};
}
Json describeCamera(Engine& engine) {
    auto s = engine.status();
    return {{"state", s["ready"] ? "on" : s["active"] ? "starting" : "off"}, {"cameras",s["cameras"]},
            {"selected", s["cameras"].empty() ? Json() : s["cameras"][s["selected"].get<size_t>()]},
            {"obs_connected",s["connected"]}, {"fps",s["fps"]}, {"adjustments",s["scene"]},
            {"error",s["error"]}, {"notice",s["notice"]}};
}
Json describeBreak(Engine& engine) {
    const auto brb = engine.status().at("brb");
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const auto left = std::max<int64_t>(0, brb["ends"].get<int64_t>() - now) / 1000;
    return {{"screen",brb["screen"]}, {"running",left > 0}, {"seconds_left",left}, {"obs_connected",brb["connected"]}};
}
// Poll the capture thread until it settles.
template<class Done> Json settle(Engine& engine, std::chrono::seconds limit, Done done) {
    const auto until = std::chrono::steady_clock::now() + limit;
    auto s = engine.status();
    while (!done(s) && std::chrono::steady_clock::now() < until) {
        std::this_thread::sleep_for(50ms);
        s = engine.status();
    }
    if (const auto error = s["error"].get<std::string>(); !error.empty()) throw std::runtime_error(error);
    return s;
}
std::string lower(std::string text) {
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c += 32;
    return text;
}
}

Json callTool(Engine& engine, std::mutex& scheduleMutex, const std::string& source,
              const std::string& name, const Json& input) {
    const auto tool = findTool(name);
    if (!tool) throw std::invalid_argument("Unknown tool.");
    validate(tool->at("inputSchema"), input);

    if (name == "get_status") {
        std::lock_guard lock(scheduleMutex);
        return {{"schedule",describeSchedule()}, {"break",describeBreak(engine)}, {"camera",describeCamera(engine)}};
    }
    if (name == "start_break" || name == "stop_break") {
        Json data{{"action","brb"}, {"seconds",name == "start_break" ? input.at("minutes").get<int>()*60 : 0}};
        if (input.contains("screen")) data["file"] = input["screen"];
        engine.command(data);
        return describeBreak(engine);
    }
    if (name == "select_dashboard") {
        engine.command({{"action","dashboard"}, {"file",input.at("file")}});
        const auto s = engine.status();
        return {{"selected",s["dashboard"]}, {"obs_connected",s["dashboardConnected"]}};
    }
    if (name == "list_dashboards") {
        auto list = Json::array(), screens = Json::array();
        for (auto& page : listDashboards()) {
            const auto file = page.at("file").get<std::string>();
            if (page.at("brb")) {
                screens.push_back(file);
                continue;
            }
            list.push_back({{"file",file}, {"follows_schedule",page.at("scheduled")},
                            {"url",source + "dashboards/" + httplib::encode_uri_component(file)}});
        }
        return {{"dashboards",list}, {"selected",engine.status()["dashboard"]},
                {"dashboard_url",source + "dashboard"}, {"brb_screens",screens}, {"brb_url",source + "brb"},
                {"camera_url",source + "obs"}};
    }
    if (name == "set_schedule") {
        const auto next = input.at("next_stream").get<std::string>();
        std::lock_guard lock(scheduleMutex);
        saveSchedule({{"Start",fileTime(input.at("current_stream"))}, {"Next",next.empty() ? "" : fileTime(next)},
                      {"LiveMinutes",input.at("length_minutes")}});
        return describeSchedule();
    }
    if (name == "start_camera") {
        const auto s = settle(engine, 5s, [](const Json& state) { return !state["scanning"]; });
        const auto& cameras = s["cameras"];
        size_t index = s["selected"].get<size_t>();
        if (input.contains("camera")) {
            const auto wanted = lower(input.at("camera"));
            for (index = 0; index < cameras.size(); ++index)
                if (lower(cameras[index]).find(wanted) != std::string::npos) break;
        }
        if (index >= cameras.size()) throw std::invalid_argument("No matching camera. Available: " + cameras.dump());
        // Leave the feed alone if this camera is already running.
        if (!s["active"] || index != s["selected"].get<size_t>())
            engine.command({{"action","start"}, {"camera",index}});
        settle(engine, 10s, [](const Json& state) { return state["ready"] || !state["active"]; });
    } else if (name == "stop_camera") {
        engine.command({{"action","stop"}});
    } else if (name == "refresh_cameras") {
        engine.command({{"action","refresh"}});
        settle(engine, 5s, [](const Json& state) { return !state["scanning"]; });
    } else if (name == "adjust_camera") {
        auto scene = engine.status().at("scene");
        scene.update(input);
        engine.command({{"action","scene"}, {"scene",scene}});
    }
    return describeCamera(engine);
}

namespace {
constexpr auto modern = "2026-07-28";
// Clients before 2026-07-28 open with an initialize handshake.
const Json versions = {modern, "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
const Json serverInfo = {{"name","obs-live-dashboard"}, {"title","OBS Live Dashboard"}, {"version","1.0.0"}};
constexpr auto instructions = "Controls the OBS Live Dashboard app on this PC: the stream schedule shown by countdown "
    "dashboards in OBS, a be right back timer, and a background-removed webcam feed. The app must be open. All times are US Eastern.";

struct ProtocolError : std::runtime_error {
    ProtocolError(int code, const std::string& message, Json data = nullptr)
        : std::runtime_error(message), code(code), data(std::move(data)) {}
    int code;
    Json data;
};

Json forward(const Json& request) {
    const auto report = [](const std::string& text, bool failed) {
        return Json{{"content",Json::array({{{"type","text"}, {"text",text}}})}, {"isError",failed}};
    };
    std::string key;
    std::ifstream(toolKeyFile) >> key;
    httplib::Client app("127.0.0.1", port);
    app.set_connection_timeout(2);
    app.set_read_timeout(25);
    const auto res = key.empty() ? httplib::Result() : app.Post("/" + key + "/tool", request.dump(), "application/json");
    if (!res || (res->status != 200 && res->status != 400))
        return report("OBS Live Dashboard is not running. Ask the user to open the app, then try again.", true);
    return report(res->body, res->status == 400);
}

Json respond(const std::string& method, const Json& params) {
    const auto meta = params.value("_meta", Json::object());
    const auto versionKey = "io.modelcontextprotocol/protocolVersion";
    const bool stateless = meta.contains(versionKey) || method == "server/discover";
    if (stateless) {
        if (!meta.contains(versionKey) || !meta.contains("io.modelcontextprotocol/clientCapabilities"))
            throw ProtocolError(-32602, "Missing protocolVersion or clientCapabilities in _meta.");
        if (meta[versionKey] != modern)
            throw ProtocolError(-32022, "Unsupported protocol version", {{"supported",versions}, {"requested",meta[versionKey]}});
    }
    Json result = Json::object();
    if (method == "initialize" && !stateless) {
        const auto requested = params.value("protocolVersion", "");
        const bool known = requested != modern && std::find(versions.begin(), versions.end(), requested) != versions.end();
        return {{"protocolVersion", known ? Json(requested) : versions[1]}, {"capabilities",{{"tools",Json::object()}}},
                {"serverInfo",serverInfo}, {"instructions",instructions}};
    } else if (method == "ping" && !stateless) {
        return result;
    } else if (method == "server/discover") {
        result = {{"supportedVersions",versions}, {"capabilities",{{"tools",Json::object()}}}, {"instructions",instructions}};
    } else if (method == "tools/list") {
        result["tools"] = tools();
    } else if (method == "tools/call") {
        const auto name = params.at("name").get<std::string>();
        if (!findTool(name)) throw ProtocolError(-32602, "Unknown tool: " + name);
        result = forward({{"name",name}, {"arguments",params.value("arguments", Json::object())}});
    } else throw ProtocolError(-32601, "Method not found");
    if (stateless) {
        result["resultType"] = "complete";
        result["_meta"] = {{"io.modelcontextprotocol/serverInfo",serverInfo}};
        if (method != "tools/call") {
            result["ttlMs"] = 3600000;
            result["cacheScope"] = "public";
        }
    }
    return result;
}

// Returns null for notifications, which get no reply.
Json handle(const std::string& line) {
    Json id;
    const auto error = [&](int code, const std::string& message, const Json& data = nullptr) {
        Json body{{"code",code}, {"message",message}};
        if (!data.is_null()) body["data"] = data;
        return Json{{"jsonrpc","2.0"}, {"id",id}, {"error",body}};
    };
    const auto message = Json::parse(line, nullptr, false);
    if (message.is_discarded()) return error(-32700, "Parse error");
    if (!message.is_object() || !message.contains("method") || !message["method"].is_string())
        return message.is_object() && message.contains("id") && !message.contains("method") ? Json() : error(-32600, "Invalid request");
    if (!message.contains("id")) return nullptr;
    id = message["id"];
    try {
        return {{"jsonrpc","2.0"}, {"id",id}, {"result",respond(message["method"], message.value("params", Json::object()))}};
    } catch (const ProtocolError& e) { return error(e.code, e.what(), e.data);
    } catch (const Json::exception&) { return error(-32602, "Invalid params"); }
}
}

int serveMcp() {
    const auto input = GetStdHandle(STD_INPUT_HANDLE), output = GetStdHandle(STD_OUTPUT_HANDLE);
    std::string pending;
    char buffer[8192];
    DWORD count = 0;
    while (ReadFile(input, buffer, sizeof buffer, &count, nullptr) && count) {
        pending.append(buffer, count);
        for (size_t end; (end = pending.find('\n')) != std::string::npos; pending.erase(0, end + 1)) {
            const auto line = pending.substr(0, end);
            if (line.find_first_not_of(" \r\t") == std::string::npos) continue;
            const auto reply = handle(line);
            if (reply.is_null()) continue;
            const auto text = reply.dump(-1, ' ', false, Json::error_handler_t::replace) + "\n";
            for (size_t sent = 0; sent < text.size(); sent += count)
                if (!WriteFile(output, text.data() + sent, static_cast<DWORD>(text.size() - sent), &count, nullptr) || !count)
                    return 0; // The client has gone.
        }
    }
    return 0;
}
}
