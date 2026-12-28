#pragma once

#include <string>
#include <vector>

namespace kumiusd::workbench {

// One of the flags by which OpenUSD and its plugins print what they are doing to the console, as the environment
// variable TF_DEBUG names them. They belong to the process, not to a stage.
struct DebugFlag {
    std::string name;
    std::string description; // Empty if its library does not give one.
    bool on = false;
    bool operator==(const DebugFlag&) const = default;
};

// Those of the libraries that are loaded, by name. A plugin brings its own when it is loaded.
std::vector<DebugFlag> debug_flags();

} // namespace kumiusd::workbench
