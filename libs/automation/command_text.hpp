#pragma once

#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/base/js/value.h>
#pragma warning(pop)
#include <string_view>
#include <vector>

namespace kumiusd::automation {

// The arguments of a command as JSON, mostly by the names of its members. Bytes that are not UTF-8
// are replaced, because JSON cannot hold them.
pxr::JsObject write_arguments(const workbench::Command&);

// The command with this ID. An argument that is left out keeps its default. Throws std::runtime_error if there is no
// such command, and for an argument that it does not have or that is of another type. Whether the command can run is
// for the workbench to decide.
workbench::Command read_command(std::string_view id, const pxr::JsObject& arguments);

struct CommandDescription {
    std::string_view id;
    workbench::Kind kind;
    // By name, the default of each argument and, where only some texts are allowed, these as `choices`.
    pxr::JsObject arguments;
};
// All commands, in the order of workbench::Command.
std::vector<CommandDescription> describe_commands();

} // namespace kumiusd::automation
