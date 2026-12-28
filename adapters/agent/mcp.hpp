#pragma once

#pragma warning(push, 0)
#include <pxr/base/js/value.h>
#pragma warning(pop)
#include <functional>
#include <optional>
#include <string>

namespace kumiusd::agent {

// Offers the operations of automation::Agent as tools of the Model Context Protocol, one line at a time. Speaks version
// 2026-07-28, and 2025-11-25 and 2025-06-18 for clients that begin with initialize.
// https://modelcontextprotocol.io/specification/2026-07-28
class McpServer {
public:
    // Carries out an operation, as automation::Agent::call() does.
    using Call = std::function<pxr::JsObject(const std::string& operation, const pxr::JsObject& arguments)>;
    explicit McpServer(Call call) : call_(std::move(call)) {}

    // The answer to a message, or nothing if it needs none.
    std::optional<std::string> answer(const std::string& line);

private:
    Call call_;
    bool initialized_ = false; // The client began with initialize, so that its requests name no version.
};

} // namespace kumiusd::agent
