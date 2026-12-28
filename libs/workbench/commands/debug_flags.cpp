#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/debug.h>
#pragma warning(pop)
#include <algorithm>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

Result Workbench::run(const SetDebugFlag& command) {
    // OpenUSD would take a name that ends with * for a pattern.
    const auto names = TfDebug::GetDebugSymbolNames();
    if (std::ranges::find(names, command.name) == names.end())
        return refused("OpenUSD has no debug flag " + one_line(command.name));
    TfDebug::SetDebugSymbolsByName(command.name, command.on);
    return succeeded();
}

} // namespace kumiusd::workbench
