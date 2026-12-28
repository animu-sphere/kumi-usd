#pragma once

#include <usd/opened_stage.hpp>
#include <workbench/camera.hpp>
#include <workbench/display.hpp>
#pragma warning(push, 0)
#include <pxr/base/gf/range3d.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <map>

namespace kumiusd::workbench {

// The bounds of a whole stage, kept in parts so that a change measures only the parts that it can affect. They are what
// bounds() gives for the root of the stage.
//
// A part is the first prim on the way down that is a component, an instance or boundable, or has an extents hint. Above
// these, OpenUSD 26.08 only unites the bounds of children, aligned with the stage's axes. So the parts can be united in
// the same way.
class StageBounds {
public:
    // Measures everything when next asked.
    void reset() { outdated_ = {pxr::SdfPath::AbsoluteRootPath()}; }
    void change(const pxr::UsdStageRefPtr&, const usd::StageChanges&);
    // A unit sphere if the stage draws nothing. Without a change, a new time alone measures nothing.
    const Sphere& measure(const pxr::UsdStageRefPtr&, pxr::UsdTimeCode, const Purposes&);
    // What measure() would give without having to measure, or null.
    const Sphere* known() const { return outdated_.empty() ? &sphere_ : nullptr; }

private:
    // The part that a prim is in, or else the prim.
    pxr::SdfPath around(const pxr::SdfPath&) const;
    // What to measure again: whole parts, or prims above them.
    pxr::SdfPathVector affected(const pxr::UsdStageRefPtr&) const;

    std::map<pxr::SdfPath, pxr::GfRange3d> parts_;
    // By the prims whose bounds, or those of prims below them, depend on prims elsewhere.
    std::map<pxr::SdfPath, pxr::SdfPathVector> targets_;
    pxr::SdfPathSet outdated_{pxr::SdfPath::AbsoluteRootPath()};
    pxr::UsdTimeCode time_;
    Purposes purposes_;
    Sphere sphere_;
};

} // namespace kumiusd::workbench
