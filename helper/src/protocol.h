// MCP without the transport: one JSON-RPC message in, its answer out. Serves both kinds of client side by side: the ones that
// open with "initialize" (2024-11-05 to 2025-11-25) and the ones that send the version with every request (2026-07-28).
#pragma once
#include <windows.h>

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "tool.h"

namespace cunductor::helper {

class Protocol {
public:
    explicit Protocol(const std::vector<Tool>& tools) : tools_(tools) {}

    // nullopt = nothing to send (a notification, or a response). Thread safe.
    std::optional<Json> answer(const Json& message, HANDLE cancel);
    // The message runs a tool, so it may take seconds.
    static bool isSlow(const Json& message);

    static Json error(const Json& id, int code, std::string text, Json data = {});

private:
    Json request(const Json& id, const std::string& method, const Json& params, HANDLE cancel);
    Json initialize(const Json& params);
    Json listTools(bool modern) const;
    Json callTool(const Json& id, const Json& params, bool modern, HANDLE cancel) const;

    const std::vector<Tool>& tools_;
    std::atomic<bool> initialized_{ false };
    mutable std::mutex mutex_;
    std::string client_;            // who sent "initialize"
};

} // namespace cunductor::helper
