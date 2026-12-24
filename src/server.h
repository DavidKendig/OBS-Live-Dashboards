// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <memory>
#include <string>
#include <json.hpp>

namespace sc {
inline constexpr int port = 17863;
// HTML pages beside the app, and whether each one follows the schedule.
nlohmann::json listDashboards();

class Server {
public:
    Server();
    ~Server();
    std::wstring studioUrl() const;
    void test(bool camera);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
