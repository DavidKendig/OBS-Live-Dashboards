// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <filesystem>
#include <string>
#include <json.hpp>

namespace sc {
using Json = nlohmann::json;
std::string readText(const std::filesystem::path& name);

// StreamSchedule.txt lives beside the executable, where OBS local file sources
// and hosted copies of the dashboards also expect it. Times are Eastern.
inline constexpr auto scheduleFile = "StreamSchedule.txt";
// The Start, Next and LiveMinutes settings as written in the file.
Json readSchedule();
// Validates, then replaces only the three settings. Start and Next use the
// file's form, 2026-12-24 7:45 PM. An empty Next is still to be announced.
void saveSchedule(const Json& settings);
// What the dashboards show now, or empty for a schedule without dates.
std::string schedulePhase(const Json& settings);
}
