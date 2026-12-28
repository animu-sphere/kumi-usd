#pragma once

#pragma warning(push, 0)
#include <pxr/base/js/json.h>
#include <pxr/base/js/value.h>
#pragma warning(pop)
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

// JSON objects as single lines, for traces and transports. Needs only OpenUSD's `js`.
namespace kumiusd::automation {

inline std::string write_line(const pxr::JsValue& value) {
    std::ostringstream text;
    pxr::JsWriter writer(text);
    pxr::JsWriteValue(&writer, value);
    return text.str();
}

// Throws std::runtime_error, whose message holds nothing of the line. The parser calls itself for each level, so deeper
// text than anything here needs is refused before it can exhaust the stack.
inline pxr::JsObject read_line(const std::string& line) {
    constexpr int depth_limit = 64;
    int depth = 0;
    bool in_string = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (in_string) {
            if (c == '\\')
                ++i;
            else if (c == '"')
                in_string = false;
        } else if (c == '"') {
            in_string = true;
        } else if (c == '[' || c == '{') {
            if (++depth > depth_limit) throw std::runtime_error("It is nested too deeply");
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    pxr::JsParseError error;
    const auto value = pxr::JsParseString(line, &error);
    if (!value.IsObject())
        throw std::runtime_error(error.reason.empty() ? "It is not a JSON object" : "It is not JSON: " + error.reason);
    return value.GetJsObject();
}

} // namespace kumiusd::automation
