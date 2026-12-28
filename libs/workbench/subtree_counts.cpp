#include <workbench/subtree_counts.hpp>
#pragma warning(push, 0)
#include <pxr/base/vt/array.h>
#include <pxr/usd/usd/primRange.h>
#include <pxr/usd/usdGeom/curves.h>
#include <pxr/usd/usdGeom/mesh.h>
#pragma warning(pop)
#include <algorithm>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

// Sorting also copes with indices that a broken file makes negative or huge.
std::size_t count_distinct(const VtIntArray& values) {
    std::vector<int> sorted(values.cbegin(), values.cend());
    std::ranges::sort(sorted);
    return std::size_t(std::ranges::unique(sorted).begin() - sorted.begin());
}

} // namespace

SubtreeCounts count_subtrees(const UsdStageRefPtr& stage, SdfPathVector roots, double time) {
    SubtreeCounts result{.time = time};
    const auto read = [&](const UsdAttribute& attribute, VtIntArray& values) {
        result.animated |= attribute.ValueMightBeTimeVarying();
        return attribute.Get(&values, time);
    };
    SdfPath::RemoveDescendentPaths(&roots);
    for (const auto& root : roots) {
        const auto top = stage->GetPrimAtPath(root);
        if (!top || !top.IsActive()) continue;
        for (const auto& prim : UsdPrimRange(top)) {
            if (prim.IsPseudoRoot()) continue;
            ++result.prims;
            ++result.types[prim.GetTypeName().GetString()];
            VtIntArray counts, indices;
            if (const UsdGeomCurves curves(prim); curves) {
                if (read(curves.GetCurveVertexCountsAttr(), counts))
                    for (const int count : counts.AsConst()) result.curve_points += std::size_t(std::max(count, 0));
            } else if (const UsdGeomMesh mesh(prim); mesh) {
                const bool complete =
                    read(mesh.GetFaceVertexCountsAttr(), counts) & read(mesh.GetFaceVertexIndicesAttr(), indices);
                if (!complete) continue;
                result.faces += counts.size();
                result.vertices += count_distinct(indices);
            }
        }
    }
    return result;
}

} // namespace kumiusd::workbench
