// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include "schedule.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace sc {
using namespace std::chrono;
namespace {
sys_seconds instant(const std::string& text) {
    static const std::regex form(R"((\d{4})-(\d{2})-(\d{2}) (\d{1,2}):(\d{2}) ([AP])M)");
    std::smatch m;
    if (!std::regex_match(text, m, form)) throw std::invalid_argument("Use a date and time such as 2026-12-24 7:45 PM.");
    const auto number = [&](int i) { return std::stoi(m[i].str()); };
    const year_month_day date{year{number(1)}, month(number(2)), day(number(3))};
    const int hour = number(4), minute = number(5);
    if (!date.ok() || hour < 1 || hour > 12 || minute > 59) throw std::invalid_argument("That date or time does not exist.");
    const auto wall = local_days{date} + hours{hour % 12 + (m[6] == "P" ? 12 : 0)} + minutes{minute};
    const auto zone = locate_zone("America/New_York");
    if (zone->get_info(wall).result == local_info::nonexistent)
        throw std::invalid_argument("That time is skipped when the clocks change. Choose another time.");
    return zone->to_sys(wall, choose::earliest);
}
}

std::string readText(const std::filesystem::path& name) {
    std::ifstream file(name, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot read " + name.string());
    return {std::istreambuf_iterator<char>(file), {}};
}

Json readSchedule() {
    static const std::regex setting(R"re(^\s*(Start|Next|LiveMinutes)\s*=\s*(?:"([^"]*)"|(\d{1,4}))\s*;?\s*$)re");
    Json result = {{"Start",""}, {"Next",""}, {"LiveMinutes",0}};
    if (!std::filesystem::exists(scheduleFile)) return result;
    std::istringstream input(readText(scheduleFile));
    for (std::string line; std::getline(input, line);) {
        std::smatch match;
        if (!std::regex_match(line, match, setting)) continue;
        if (match[3].matched) result[match[1].str()] = std::stoi(match[3].str());
        else result[match[1].str()] = match[2].str();
    }
    return result;
}

void saveSchedule(const Json& data) {
    const auto start = data.at("Start").get<std::string>(), next = data.at("Next").get<std::string>();
    const int length = data.at("LiveMinutes").get<int>();
    if (length < 1 || length > 1440) throw std::invalid_argument("Choose a stream length of up to 24 hours.");
    const auto first = instant(start);
    if (!next.empty() && instant(next) < first + minutes{length})
        throw std::invalid_argument("The next stream must start after the current stream ends.");
    std::vector<std::pair<std::string, std::string>> settings{
        {"Start", "\"" + start + "\""}, {"Next", "\"" + next + "\""}, {"LiveMinutes", std::to_string(length)}};

    std::string text, line;
    if (std::filesystem::exists(scheduleFile)) text = readText(scheduleFile);
    const std::string newline = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    std::istringstream input(text);
    std::string output;
    static const std::regex setting(R"(^\s*(Start|Next|LiveMinutes)\s*=.*)");
    while (std::getline(input, line)) {
        if (line.ends_with('\r')) line.pop_back();
        if (std::smatch match; std::regex_match(line, match, setting)) {
            const auto key = match[1].str();
            auto found = std::find_if(settings.begin(), settings.end(), [&](auto& s) { return s.first == key; });
            if (found == settings.end()) continue; // Drop a duplicate of a setting already written.
            line = key + " = " + found->second;
            settings.erase(found);
        }
        output += line + newline;
    }
    for (auto& [key, value] : settings) output += key + " = " + value + newline;

    const std::string staged = std::string(scheduleFile) + ".tmp";
    {
        std::ofstream file(staged, std::ios::binary | std::ios::trunc);
        if (!(file << output).flush()) throw std::runtime_error("Cannot write the schedule.");
    }
    std::filesystem::rename(staged, scheduleFile);
}

std::string schedulePhase(const Json& settings) {
    try {
        const auto now = system_clock::now();
        const auto length = minutes{settings.at("LiveMinutes").get<int>()};
        const auto first = instant(settings.at("Start"));
        const std::string next = settings.at("Next");
        if (now < first) return "pre-stream";
        if (now < first + length) return "live";
        if (next.empty()) return "ended";
        const auto second = instant(next);
        return now < second ? "post-stream" : now < second + length ? "live" : "ended";
    } catch (const std::exception&) { return {}; }
}
}
