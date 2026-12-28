#pragma once

#include <workbench/display.hpp>
#pragma warning(push, 0)
#include <pxr/base/gf/bbox3d.h>
#include <pxr/base/gf/camera.h>
#include <pxr/base/gf/range3d.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace kumiusd::workbench {

struct Sphere {
    pxr::GfVec3d center{0};
    double radius = 1;
};

// Nothing for a range without a finite size.
std::optional<Sphere> around(const pxr::GfRange3d&);

// Instances of prims by their index, where not the whole prim is meant.
using Instances = std::map<pxr::SdfPath, std::set<int>>;

// Around what the prims draw at a time for these purposes, or nothing if they draw nothing that has an extent. Inactive
// prims are left out. Of a point instancer in `instances`, only those count.
std::optional<Sphere> bounds(const pxr::UsdStageRefPtr&, const pxr::SdfPathVector&, pxr::UsdTimeCode, const Purposes&,
                             const Instances& instances = {});
// The same as boxes, first aligned with the stage's axes and then oriented with the prims. Two, or none.
std::vector<pxr::GfBBox3d> boxes(const pxr::UsdStageRefPtr&, const pxr::SdfPathVector&, pxr::UsdTimeCode,
                                 const Purposes&, const Instances& instances = {});

// The camera prims of a stage in the order of the tree, as usdview finds them: not those that are inactive, undefined,
// abstract, or in an instance.
pxr::SdfPathVector find_cameras(const pxr::UsdStageRefPtr&);

// Whether a change of the property alone can change what bounds() gives. When in doubt, it can.
bool may_change_bounds(const pxr::UsdStageRefPtr&, const pxr::SdfPath& property);

// A camera that people move around a point. Its angles are usdview's, so that it turns in the same way.
class FreeCamera {
public:
    // Looks at the whole sphere along -Z, or along +Y where Z is up.
    FreeCamera(bool z_up, const Sphere&, double fov = default_fov, double aspect = 1);
    // Shows what another camera does, and turns around the point it focuses on. Without a focus distance, that point is
    // beside the center of the stage's sphere.
    FreeCamera(const pxr::GfCamera&, bool z_up, const Sphere& stage);

    void orbit(double left, double up); // In degrees.
    void pan(double right, double up);  // In stage units.
    // Scales the distance or, for an orthographic camera, what it shows. Stops where the stage is out of proportion.
    void zoom(double factor, const Sphere& stage);
    // Fits the sphere into the view, whatever the viewport's shape, without turning.
    void frame(const Sphere&);

    // Changes the lens, without moving. False for an orthographic camera, which has no field of view.
    bool set_fov(double degrees);
    // Sets the width of what the lens shows by its height, which stays.
    void set_aspect(double ratio) { lens_.SetHorizontalAperture(float(lens_.GetVerticalAperture() * ratio)); }
    double aspect() const { return lens_.GetAspectRatio(); }

    // The camera with its clipping planes. A plane that is given holds, and the other one gives way to it.
    pxr::GfCamera view(const Sphere& stage, const Clipping&) const;
    // How many stage units a viewport of this aspect ratio shows from bottom to top, at the point the camera turns around.
    double view_height(double aspect) const;

private:
    bool orthographic() const { return lens_.GetProjection() == pxr::GfCamera::Orthographic; }
    void scale_lens(double);
    pxr::GfMatrix4d transform() const;

    pxr::GfCamera lens_; // Only its projection. The rest is in the members below.
    pxr::GfVec3d center_{0};
    double distance_ = 1;
    double theta_ = 0, phi_ = 0, psi_ = 0; // In degrees.
    bool z_up_;
};

} // namespace kumiusd::workbench
