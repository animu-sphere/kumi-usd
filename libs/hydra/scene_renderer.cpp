#include <hydra/scene_renderer.hpp>
#pragma warning(push, 0)
#include <pxr/base/gf/camera.h>
#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/imaging/cameraUtil/conformWindow.h>
#include <pxr/imaging/cameraUtil/framing.h>
#include <pxr/imaging/glf/simpleLight.h>
#include <pxr/imaging/glf/simpleMaterial.h>
#include <pxr/imaging/hd/driver.h>
#include <pxr/imaging/hd/tokens.h>
#include <pxr/imaging/hdx/tokens.h>
#include <pxr/imaging/hgi/hgi.h>
#include <pxr/imaging/hgi/tokens.h>
#include <pxr/usd/usdGeom/bboxCache.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/metrics.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usdImaging/usdImagingGL/engine.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::hydra {

namespace {

constexpr double free_camera_degrees = 60; // As in usdview.

UsdImagingGLEngine::Parameters engine_parameters(Hgi& hgi, const TfToken& renderer) {
    UsdImagingGLEngine::Parameters parameters;
    parameters.driver = {HgiTokens->renderDriver, VtValue(&hgi)};
    parameters.rendererPluginId = renderer;
    return parameters;
}

// A sphere around everything drawn, or a unit sphere for a stage that draws nothing.
struct Bounds {
    GfVec3d center{0};
    double radius = 1;
};

Bounds stage_bounds(const UsdStageRefPtr& stage) {
    UsdGeomBBoxCache cache(UsdTimeCode(stage->GetStartTimeCode()), {UsdGeomTokens->default_, UsdGeomTokens->proxy},
                           /*useExtentsHint=*/true);
    const auto range = cache.ComputeWorldBound(stage->GetPseudoRoot()).ComputeAlignedRange();
    const auto radius = range.GetSize().GetLength() / 2;
    if (range.IsEmpty() || !(radius > 0) || !std::isfinite(radius)) return {};
    return {range.GetMidpoint(), radius};
}

std::string available_renderers() {
    std::string result;
    for (const auto& id : UsdImagingGLEngine::GetRendererPlugins()) result += "\n  " + id.GetString();
    return result;
}

} // namespace

const TfToken& storm() {
    static const TfToken name("HdStormRendererPlugin");
    return name;
}

struct SceneRenderer::Impl {
    Impl(Hgi& hgi, UsdStageRefPtr opened, const SdfPath& path, const TfToken& renderer)
        : stage(std::move(opened)), camera(path), engine(engine_parameters(hgi, renderer)) {}

    // The view's frustum for the camera at this time.
    GfFrustum frustum(double aspect, UsdTimeCode time) const {
        if (!camera.IsEmpty()) return UsdGeomCamera(stage->GetPrimAtPath(camera)).GetCamera(time).GetFrustum();
        // The narrower axis spans the field of view, so the sphere fits a window of any shape.
        GfFrustum result;
        const auto distance = bounds.radius / std::sin(free_camera_degrees / 2 * std::numbers::pi / 180);
        result.SetPerspective(free_camera_degrees, /*isFovVertical=*/aspect >= 1, aspect,
                              (distance - bounds.radius) / 2, distance + bounds.radius * 2);
        // A camera looks along -Z with +Y up. On a Z-up stage it is tilted to look along +Y.
        const GfRotation rotation(GfVec3d::XAxis(), z_up ? 90 : 0);
        result.SetRotation(rotation);
        result.SetPosition(bounds.center + rotation.TransformDir(GfVec3d(0, 0, distance)));
        return result;
    }

    UsdStageRefPtr stage;
    SdfPath camera;
    Bounds bounds;
    bool z_up = false;
    UsdImagingGLEngine engine;
};

SceneRenderer::SceneRenderer(Hgi& hgi, UsdStageRefPtr stage, const SdfPath& camera, const TfToken& renderer) {
    if (!camera.IsEmpty() && !UsdGeomCamera(stage->GetPrimAtPath(camera)))
        throw std::runtime_error("The stage has no camera at " + camera.GetString());
    const auto plugins = UsdImagingGLEngine::GetRendererPlugins();
    if (std::find(plugins.begin(), plugins.end(), renderer) == plugins.end())
        throw std::runtime_error("OpenUSD found no renderer " + renderer.GetString() +
                                 ". It found:" + available_renderers());
    impl_ = std::make_unique<Impl>(hgi, std::move(stage), camera, renderer);
    auto& engine = impl_->engine;
    if (engine.GetCurrentRendererId() != renderer || !engine.SetRendererAov(HdAovTokens->color))
        throw std::runtime_error("The renderer " + renderer.GetString() + " did not start");
    // Merlin compresses highlights unless told otherwise. render() promises linear color, as Storm gives.
    const TfToken tone_mapping("merlin:toneMapping");
    for (const auto& setting : engine.GetRendererSettingsList())
        if (setting.key == tone_mapping) engine.SetRendererSetting(tone_mapping, VtValue(std::string("none")));
    engine.SetEnablePresentation(false); // The caller presents; Hydra would copy into an OpenGL framebuffer.
    if (camera.IsEmpty()) {
        impl_->bounds = stage_bounds(impl_->stage);
        impl_->z_up = UsdGeomGetStageUpAxis(impl_->stage) == UsdGeomTokens->z;
    }
}

SceneRenderer::~SceneRenderer() = default;

HgiTextureHandle SceneRenderer::render(int width, int height, UsdTimeCode time) {
    auto& engine = impl_->engine;
    const auto frustum = impl_->frustum(double(width) / height, time);
    engine.SetRenderBufferSize({width, height});
    engine.SetFraming(CameraUtilFraming(GfRect2i({0, 0}, width, height)));
    engine.SetOverrideWindowPolicy(CameraUtilFit); // Shows all of the camera's view.
    if (impl_->camera.IsEmpty())
        engine.SetCameraState(frustum.ComputeViewMatrix(), frustum.ComputeProjectionMatrix());
    else
        engine.SetCameraPath(impl_->camera);

    // usdview's defaults: a light at the camera, besides the stage's own, and its material for unshaded prims.
    GlfSimpleLight light;
    const auto& eye = frustum.GetPosition();
    light.SetPosition({float(eye[0]), float(eye[1]), float(eye[2]), 1});
    light.SetTransform(frustum.ComputeViewInverse());
    light.SetAmbient(GfVec4f(0));
    GlfSimpleMaterial material;
    material.SetAmbient({0.2f, 0.2f, 0.2f, 1});
    material.SetSpecular({0.1f, 0.1f, 0.1f, 1});
    material.SetShininess(32);
    engine.SetLightingState({light}, material, {0.01f, 0.01f, 0.01f, 1});

    UsdImagingGLRenderParams params;
    params.frame = time;
    params.clearColor = GfVec4f(background.data());
    params.colorCorrectionMode = HdxColorCorrectionTokens->disabled; // Keeps the output linear.
    engine.Render(impl_->stage->GetPseudoRoot(), params);
    const auto color = engine.GetAovTexture(HdAovTokens->color);
    if (!color) throw std::runtime_error("Hydra produced no color output");
    return color;
}

bool SceneRenderer::converged() const { return impl_->engine.IsConverged(); }

VtDictionary SceneRenderer::statistics() const { return impl_->engine.GetRenderStats(); }

} // namespace kumiusd::hydra
