#pragma once

#pragma warning(push, 0)
#include <pxr/base/gf/camera.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <map>
#include <optional>
#include <set>

namespace kumiusd::workbench {

struct Sphere {
    pxr::GfVec3d center{0};
    double radius = 1;
};

// Instances of prims by their index, where not the whole prim is meant.
using Instances = std::map<pxr::SdfPath, std::set<int>>;

// Around what the prims draw at a time, or nothing if they draw nothing that has an extent. Inactive prims are left out.
// Of a point instancer in `instances`, only those count.
std::optional<Sphere> bounds(const pxr::UsdStageRefPtr&, const pxr::SdfPathVector&, pxr::UsdTimeCode,
                             const Instances& instances = {});

// Whether a change of the property alone can change what bounds() gives. When in doubt, it can.
bool may_change_bounds(const pxr::UsdStageRefPtr&, const pxr::SdfPath& property);

// A camera that people move around a point. Its angles are usdview's, so that it turns in the same way.
class FreeCamera {
public:
    // Looks at the whole sphere along -Z, or along +Y where Z is up.
    FreeCamera(bool z_up, const Sphere&);
    // Shows what another camera does, and turns around the point it focuses on. Without a focus distance, that point is
    // beside the center of the stage's sphere.
    FreeCamera(const pxr::GfCamera&, bool z_up, const Sphere& stage);

    void orbit(double left, double up); // In degrees.
    void pan(double right, double up);  // In stage units.
    // Scales the distance or, for an orthographic camera, what it shows. Stops where the stage is out of proportion.
    void zoom(double factor, const Sphere& stage);
    // Fits the sphere into the view, whatever the viewport's shape, without turning.
    void frame(const Sphere&);

    // The camera with clipping planes that keep the stage in view.
    pxr::GfCamera view(const Sphere& stage) const;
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
