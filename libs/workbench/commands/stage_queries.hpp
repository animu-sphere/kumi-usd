#pragma once

// What both the commands and the workbench ask a stage. Only for this library.
#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usdGeom/camera.h>
#pragma warning(pop)

namespace kumiusd::workbench {

inline bool has_camera(const pxr::UsdStageRefPtr& stage, const pxr::SdfPath& path) {
    const auto prim = path.IsPrimPath() ? stage->GetPrimAtPath(path) : pxr::UsdPrim();
    return prim && prim.IsActive() && pxr::UsdGeomCamera(prim);
}

inline bool in_instance(const pxr::UsdPrim& prim) {
    return prim.IsInstanceProxy() || prim.IsInPrototype() || prim.IsPrototype();
}

inline bool activatable(const pxr::UsdPrim& prim) { return prim && !prim.IsPseudoRoot() && !in_instance(prim); }

// By usdview's rule.
inline bool loadable(const pxr::UsdPrim& prim) {
    return prim && prim.IsActive() && !prim.IsPrototype() && !prim.IsInPrototype() &&
           (prim.IsGroup() || prim.HasAuthoredPayloads());
}

inline TimeRange range_of(const pxr::UsdStageRefPtr& stage) {
    return {stage->GetStartTimeCode(), stage->GetEndTimeCode()};
}

} // namespace kumiusd::workbench
