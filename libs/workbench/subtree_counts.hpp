#pragma once

#pragma warning(push, 0)
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <cstddef>
#include <map>
#include <string>

namespace kumiusd::workbench {

// What is in a part of a stage, as usdview counts it: prims that are active, loaded, defined and not abstract, without
// what instances share.
struct SubtreeCounts {
    std::size_t prims = 0;                    // Without the stage's root.
    std::map<std::string, std::size_t> types; // Prims by their type name, which is empty for those without one.
    std::size_t curve_points = 0;             // Of curves.
    // Of meshes. Only points that a face uses count.
    std::size_t vertices = 0, faces = 0;
    double time = 0;       // Of the curves and meshes.
    bool animated = false; // They can differ at other times.

    bool operator==(const SubtreeCounts&) const = default;
};

// Counts these prims and all below them, each once. Visits them all, and reads every mesh.
SubtreeCounts count_subtrees(const pxr::UsdStageRefPtr&, pxr::SdfPathVector, double time);

} // namespace kumiusd::workbench
