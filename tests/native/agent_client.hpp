#pragma once

#include <application.hpp>
#include <pxr/base/js/value.h>
#include <string>

namespace kumiusd::native {

// An agent outside of the window, as kumi-usd-mcp connects one, while the window goes on as it does for a person.
class AgentClient {
public:
    // Connects at the name that the application has then.
    explicit AgentClient(Application& app) : app_(app) {}

    pxr::JsObject operator()(const std::string& tool, const pxr::JsObject& arguments = {});

private:
    Application& app_;
};

// A text of an agent's reply. Empty without one.
std::string told(const pxr::JsObject& reply, const char* member);

} // namespace kumiusd::native
