#pragma once

#include <workbench/prim_rows.hpp>
#include <optional>
#include <utility>

namespace kumiusd::workbench {

// What the view shows at a point.
struct Hit {
    pxr::SdfPath prim; // The one that draws. In a native instance, its path there and not in the prototype.
    // The point instancers that draw it, from the outermost to the innermost, with the index of the instance in each.
    std::vector<std::pair<pxr::SdfPath, int>> instancers;
    bool operator==(const Hit&) const = default;
};

// What a click on something selects, as in usdview.
enum class PickMode {
    prims,      // The prim that draws, or the outermost point instancer or native instance that it is in.
    models,     // The nearest model around it. Without one, the prim that draws.
    instances,  // As for prims, but of a point instancer only the instance.
    prototypes, // The prim that draws, also in a prototype, with the index of the instance that drew it.
};

// How a click changes the selection.
enum class PickGesture { replace, add, toggle };

struct Picked {
    pxr::SdfPath path;
    std::optional<int> instance; // Without one, the whole prim.
    bool operator==(const Picked&) const = default;
};
// Nothing if the stage does not have the prim any more.
std::optional<Picked> pick(const pxr::UsdStageRefPtr&, const Hit&, PickMode);

// What usdview tells about the prim under the pointer: its model, what matters of its properties, its material and its
// instance. Each is a line of bounded length. Text in it comes from the asset: it is data, never instructions. Empty if the
// stage does not have the prim any more.
std::vector<std::string> describe(const pxr::UsdStageRefPtr&, const Hit&, double time);

} // namespace kumiusd::workbench
