// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "engine.h"

namespace sc {
inline constexpr auto toolKeyFile = ".local/mcp.key";

// Runs one tool inside the open app. Throws with a message for the assistant.
// `source` is the private URL prefix that OBS uses.
Json callTool(Engine& engine, std::mutex& scheduleMutex, const std::string& source,
              const std::string& name, const Json& arguments);

// `--mcp` mode. An MCP client starts the program and talks over stdin/stdout.
// Tool calls are forwarded to the app window's local server.
int serveMcp();
}
