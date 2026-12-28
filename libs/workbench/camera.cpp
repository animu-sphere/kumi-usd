#include <workbench/camera.hpp>
#pragma warning(push, 0)
#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/math.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/range1f.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>
#include <pxr/usd/usdGeom/bboxCache.h>
#include <pxr/usd/usdGeom/boundable.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/pointInstancer.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usd/typed.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string_view>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

GfMatrix4d rotation(const GfVec3d& axis, double degrees) { return GfMatrix4d(1).SetRotate(GfRotation(axis, degrees)); }

// From a camera's own axes, where Y is up, to the stage's.
GfMatrix4d upright(bool z_up) { return rotation(GfVec3d::XAxis(), z_up ? 90 : 0); }

double turned(double degrees, double by) { return std::remainder(degrees + by, 360); }

struct Extent {
    GfRange3d aligned;
    GfBBox3d oriented;
};

Extent measure(const UsdStageRefPtr& stage, const SdfPathVector& paths, UsdTimeCode time, const Purposes& purposes,
               const Instances& instances) {
    UsdGeomBBoxCache cache(time, tokens(purposes), /*useExtentsHint=*/true);
    Extent result;
    const auto add = [&](const GfBBox3d& box) {
        result.aligned.UnionWith(box.ComputeAlignedRange());
        result.oriented = GfBBox3d::Combine(result.oriented, box);
    };
    for (const auto& path : paths) {
        const auto prim = stage->GetPrimAtPath(path);
        if (!prim || !prim.IsActive()) continue;
        const auto chosen = instances.find(path);
        if (const UsdGeomPointInstancer instancer(prim); instancer && chosen != instances.end()) {
            const auto count = int(instancer.GetInstanceCount(time));
            for (const auto index : chosen->second)
                if (index < count) add(cache.ComputePointInstanceWorldBound(instancer, index));
        } else {
            add(cache.ComputeWorldBound(prim));
        }
    }
    return result;
}

} // namespace

std::optional<Sphere> around(const GfRange3d& range) {
    const auto radius = range.IsEmpty() ? 0 : range.GetSize().GetLength() / 2;
    if (!(radius > 0) || !std::isfinite(radius)) return {};
    return Sphere{range.GetMidpoint(), radius};
}

std::optional<Sphere> bounds(const UsdStageRefPtr& stage, const SdfPathVector& paths, UsdTimeCode time,
                             const Purposes& purposes, const Instances& instances) {
    return around(measure(stage, paths, time, purposes, instances).aligned);
}

std::vector<GfBBox3d> boxes(const UsdStageRefPtr& stage, const SdfPathVector& paths, UsdTimeCode time,
                            const Purposes& purposes, const Instances& instances) {
    const auto extent = measure(stage, paths, time, purposes, instances);
    if (!around(extent.aligned)) return {};
    return {GfBBox3d(extent.aligned), extent.oriented};
}

SdfPathVector find_cameras(const UsdStageRefPtr& stage) {
    SdfPathVector result;
    for (const auto& prim : stage->Traverse())
        if (prim.IsA<UsdGeomCamera>()) result.push_back(prim.GetPath());
    return result;
}

bool may_change_bounds(const UsdStageRefPtr& stage, const SdfPath& property) {
    const auto prim = stage->GetPrimAtPath(property.GetPrimPath());
    if (!prim) return true;
    const std::string_view name = property.GetNameToken().GetString();
    const auto starts = [&](std::initializer_list<std::string_view> prefixes) {
        return std::ranges::any_of(prefixes, [&](auto prefix) { return name.starts_with(prefix); });
    };
    // The extent of what draws can be computed from any property, by a plugin too, so only what colors it is left out.
    if (prim.IsA<UsdGeomBoundable>())
        return !starts({"material:binding", "primvars:displayColor", "primvars:displayOpacity"});
    // Of the prims around it, what places, hides or poses it, or gives its extent.
    if (prim.IsA<UsdGeomImageable>() || !prim.IsA<UsdTyped>())
        return starts({"xformOp", "visibility", "purpose", "extentsHint", "skel:"});
    // Others draw nothing, but a skeleton's animation moves what does. Shaders have only these.
    return !starts({"inputs:", "outputs:", "info:"});
}

FreeCamera::FreeCamera(bool z_up, const Sphere& sphere, double fov, double aspect) : z_up_(z_up) {
    lens_.SetPerspectiveFromAspectRatioAndFieldOfView(float(aspect), float(fov), GfCamera::FOVVertical);
    frame(sphere);
}

FreeCamera::FreeCamera(const GfCamera& camera, bool z_up, const Sphere& stage) : FreeCamera(z_up, stage) {
    // A camera that shows nothing keeps the default lens.
    if (camera.GetHorizontalAperture() > 0 && camera.GetVerticalAperture() > 0 && camera.GetFocalLength() > 0)
        lens_ = camera;
    const auto frustum = camera.GetFrustum(); // Without the scale that the camera's transform can have.
    const auto direction = frustum.ComputeViewDirection();
    distance_ = camera.GetFocusDistance();
    if (!(distance_ > 0)) distance_ = GfDot(stage.center - frustum.GetPosition(), direction);
    if (!(distance_ > 0)) distance_ = stage.radius;
    center_ = frustum.GetPosition() + direction * distance_;
    const auto angles = (GfMatrix4d(1).SetRotate(frustum.GetRotation()) * upright(z_up).GetInverse())
                            .ExtractRotation()
                            .Decompose(GfVec3d::YAxis(), GfVec3d::XAxis(), GfVec3d::ZAxis());
    theta_ = -angles[0];
    phi_ = -angles[1];
    psi_ = -angles[2];
}

void FreeCamera::orbit(double left, double up) {
    theta_ = turned(theta_, left);
    phi_ = turned(phi_, up);
}

void FreeCamera::pan(double right, double up) { center_ += transform().TransformDir(GfVec3d(right, up, 0)); }

void FreeCamera::zoom(double factor, const Sphere& stage) {
    const auto size = orthographic() ? view_height(1) : distance_;
    const auto next = std::clamp(size * factor, stage.radius * 1e-5, stage.radius * 1e5);
    if (orthographic())
        scale_lens(next / size);
    else
        distance_ = next;
}

void FreeCamera::frame(const Sphere& sphere) {
    center_ = sphere.center;
    // An aperture that is off center would move the sphere out of the middle.
    lens_.SetHorizontalApertureOffset(0);
    lens_.SetVerticalApertureOffset(0);
    const double aperture = std::min(lens_.GetHorizontalAperture(), lens_.GetVerticalAperture());
    if (orthographic()) {
        scale_lens(2 * sphere.radius / (aperture * GfCamera::APERTURE_UNIT));
        distance_ = 2 * sphere.radius;
    } else {
        distance_ = sphere.radius / std::sin(std::atan(aperture / 2 / lens_.GetFocalLength()));
    }
}

bool FreeCamera::set_fov(double degrees) {
    if (orthographic()) return false;
    lens_.SetFocalLength(float(lens_.GetVerticalAperture() / 2 / std::tan(GfDegreesToRadians(degrees) / 2)));
    return true;
}

GfCamera FreeCamera::view(const Sphere& stage, const Clipping& clipping) const {
    auto pose = transform();
    const auto depth = [&] { return -pose.GetInverse().Transform(stage.center)[2]; }; // Of the stage's center.
    // Moving an orthographic camera back changes nothing but what it clips. Given planes count from where it is.
    if (orthographic() && clipping == Clipping{})
        pose = GfMatrix4d(1).SetTranslate(GfVec3d(0, 0, std::max(0., 2 * stage.radius - depth()))) * pose;
    // The margins let the stage move without a new measurement. Near the stage or in it, some depth precision is traded
    // for seeing what is close to the camera; far away costs almost none.
    double near_plane = std::max((depth() - stage.radius) / 2, distance_ / 100);
    double far_plane = std::max(depth(), distance_) + stage.radius * 100;
    if (!clipping.automatic) near_plane = 1, far_plane = 2'000'000;
    near_plane = clipping.near_plane.value_or(near_plane);
    far_plane = clipping.far_plane.value_or(far_plane);
    if (!(near_plane < far_plane)) {
        if (clipping.near_plane)
            far_plane = near_plane * 1000;
        else
            near_plane = far_plane / 1000;
    }
    GfCamera result = lens_;
    result.SetTransform(pose);
    result.SetClippingRange({float(near_plane), float(far_plane)});
    result.SetClippingPlanes({});
    result.SetFocusDistance(float(distance_));
    return result;
}

double FreeCamera::view_height(double aspect) const {
    const auto scale = orthographic() ? GfCamera::APERTURE_UNIT : distance_ / lens_.GetFocalLength();
    // The viewport shows all of the lens's view, and more in one direction.
    return scale * std::max<double>(lens_.GetVerticalAperture(), lens_.GetHorizontalAperture() / aspect);
}

void FreeCamera::scale_lens(double factor) {
    lens_.SetHorizontalAperture(float(lens_.GetHorizontalAperture() * factor));
    lens_.SetVerticalAperture(float(lens_.GetVerticalAperture() * factor));
    lens_.SetHorizontalApertureOffset(float(lens_.GetHorizontalApertureOffset() * factor));
    lens_.SetVerticalApertureOffset(float(lens_.GetVerticalApertureOffset() * factor));
}

GfMatrix4d FreeCamera::transform() const {
    return GfMatrix4d(1).SetTranslate(GfVec3d(0, 0, distance_)) * rotation(GfVec3d::ZAxis(), -psi_) *
           rotation(GfVec3d::XAxis(), -phi_) * rotation(GfVec3d::YAxis(), -theta_) * upright(z_up_) *
           GfMatrix4d(1).SetTranslate(center_);
}

} // namespace kumiusd::workbench
