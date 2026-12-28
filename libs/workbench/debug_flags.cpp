#include <workbench/debug_flags.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/debug.h>
#pragma warning(pop)

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

std::vector<DebugFlag> debug_flags() {
    std::vector<DebugFlag> result;
    for (auto& name : TfDebug::GetDebugSymbolNames()) {
        auto description = TfDebug::GetDebugSymbolDescription(name);
        const bool on = TfDebug::IsDebugSymbolNameEnabled(name);
        result.push_back({std::move(name), std::move(description), on});
    }
    return result;
}

} // namespace kumiusd::workbench
