#include <hydra/scene_renderer.hpp>
#pragma warning(push, 0)
#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/imaging/cameraUtil/conformWindow.h>
#include <pxr/imaging/cameraUtil/framing.h>
#include <pxr/imaging/glf/simpleLight.h>
#include <pxr/imaging/glf/simpleMaterial.h>
#include <pxr/imaging/hd/driver.h>
#include <pxr/imaging/hd/tokens.h>
#include <pxr/imaging/hdx/pickTask.h>
#include <pxr/imaging/hdx/tokens.h>
#include <pxr/imaging/hgi/hgi.h>
#include <pxr/imaging/hgi/tokens.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usdGeom/metrics.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usdImaging/usdImagingGL/engine.h>
#pragma warning(pop)
#include <algorithm>
#include <stdexcept>
#include <utility>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::hydra {

namespace {

UsdImagingGLEngine::Parameters engine_parameters(Hgi& hgi, const TfToken& renderer) {
    UsdImagingGLEngine::Parameters parameters;
    parameters.driver = {HgiTokens->renderDriver, VtValue(&hgi)};
    parameters.rendererPluginId = renderer;
    return parameters;
}

std::string available_renderers() {
    std::string result;
    for (const auto& id : UsdImagingGLEngine::GetRendererPlugins()) result += "\n  " + id.GetString();
    return result;
}

UsdImagingGLDrawMode draw_mode(DrawMode mode) {
    switch (mode) {
        case DrawMode::points:
            return UsdImagingGLDrawMode::DRAW_POINTS;
        case DrawMode::wireframe:
            return UsdImagingGLDrawMode::DRAW_WIREFRAME;
        case DrawMode::wireframe_on_surface:
            return UsdImagingGLDrawMode::DRAW_WIREFRAME_ON_SURFACE;
        case DrawMode::flat:
            return UsdImagingGLDrawMode::DRAW_SHADED_FLAT;
        case DrawMode::smooth:
            break;
        case DrawMode::geometry:
            return UsdImagingGLDrawMode::DRAW_GEOM_ONLY;
        case DrawMode::geometry_flat:
            return UsdImagingGLDrawMode::DRAW_GEOM_FLAT;
        case DrawMode::geometry_smooth:
            return UsdImagingGLDrawMode::DRAW_GEOM_SMOOTH;
    }
    return UsdImagingGLDrawMode::DRAW_SHADED_SMOOTH;
}

// As usdview lights a stage, besides the stage's own lights.
GlfSimpleLightVector lights(const Display& display, const GfFrustum& frustum, bool z_up) {
    GlfSimpleLightVector result;
    if (display.mode == DrawMode::points || display.mode == DrawMode::wireframe || display.mode == DrawMode::geometry)
        return result;
    if (display.camera_light) {
        GlfSimpleLight light;
        const auto& eye = frustum.GetPosition();
        light.SetPosition({float(eye[0]), float(eye[1]), float(eye[2]), 1});
        light.SetTransform(frustum.ComputeViewInverse());
        light.SetAmbient(GfVec4f(0));
        result.push_back(light);
    }
    if (display.dome_light) {
        GlfSimpleLight light;
        light.SetIsDomeLight(true);
        if (z_up) light.SetTransform(GfMatrix4d(1).SetRotate(GfRotation(GfVec3d::XAxis(), 90)));
        result.push_back(light);
    }
    return result;
}

} // namespace

const TfToken& storm() {
    static const TfToken name("HdStormRendererPlugin");
    return name;
}

std::string display_name(const TfToken& renderer) {
    const auto name = UsdImagingGLEngine::GetRendererDisplayName(renderer);
    return name.empty() ? renderer.GetString() : name;
}

struct SceneRenderer::Impl {
    Impl(Hgi& hgi, UsdStageRefPtr opened, const TfToken& renderer)
        : stage(std::move(opened)), engine(engine_parameters(hgi, renderer)) {}

    UsdStageRefPtr stage;
    UsdImagingGLEngine engine;
    std::optional<SdfPathVector> highlight; // Not given to the engine yet.
    // Of the last image, for picking in it.
    struct Image {
        GfFrustum frustum;
        GfVec2i size;
        UsdImagingGLRenderParams params;
    };
    std::optional<Image> image;
};

SceneRenderer::SceneRenderer(Hgi& hgi, UsdStageRefPtr stage, const TfToken& renderer) {
    const auto plugins = UsdImagingGLEngine::GetRendererPlugins();
    if (std::find(plugins.begin(), plugins.end(), renderer) == plugins.end())
        throw std::runtime_error("OpenUSD found no renderer " + renderer.GetString() +
                                 ". It found:" + available_renderers());
    impl_ = std::make_unique<Impl>(hgi, std::move(stage), renderer);
    auto& engine = impl_->engine;
    if (engine.GetCurrentRendererId() != renderer || !engine.SetRendererAov(HdAovTokens->color))
        throw std::runtime_error("The renderer " + renderer.GetString() + " did not start");
    // Merlin compresses highlights unless told otherwise. render() promises linear color, as Storm gives.
    const TfToken tone_mapping("merlin:toneMapping");
    for (const auto& setting : engine.GetRendererSettingsList())
        if (setting.key == tone_mapping) engine.SetRendererSetting(tone_mapping, VtValue(std::string("none")));
    engine.SetSelectionColor({1, 1, 0, 0.5f}); // usdview's default.
    engine.SetEnablePresentation(false);       // The caller presents; Hydra would copy into an OpenGL framebuffer.
}

SceneRenderer::~SceneRenderer() = default;

HgiTextureHandle SceneRenderer::render(int width, int height, UsdTimeCode time, const View& view,
                                       const Display& display) {
    auto& engine = impl_->engine;
    auto frustum = view.camera.GetFrustum();
    CameraUtilConformWindow(&frustum, CameraUtilFit, double(width) / height); // Shows all of the camera's view.
    engine.SetRenderBufferSize({width, height});
    engine.SetFraming(CameraUtilFraming(GfRect2i({0, 0}, width, height)));
    engine.SetOverrideWindowPolicy(CameraUtilFit);
    if (view.prim.IsEmpty())
        engine.SetCameraState(frustum.ComputeViewMatrix(), frustum.ComputeProjectionMatrix());
    else
        engine.SetCameraPath(view.prim);

    const bool z_up = UsdGeomGetStageUpAxis(impl_->stage) == UsdGeomTokens->z;
    GlfSimpleMaterial material; // usdview's, for prims without one.
    material.SetAmbient({0.2f, 0.2f, 0.2f, 1});
    material.SetSpecular({0.1f, 0.1f, 0.1f, 1});
    material.SetShininess(32);
    engine.SetLightingState(lights(display, frustum, z_up), material, {0.01f, 0.01f, 0.01f, 1});

    UsdImagingGLRenderParams params;
    params.frame = time;
    params.drawMode = draw_mode(display.mode);
    params.complexity = display.complexity;
    params.showGuides = display.guides;
    params.showProxy = display.proxies;
    params.showRender = display.renders;
    params.enableSceneLights = display.scene_lights;
    params.clearColor = display.background;
    params.bboxes = display.boxes;
    params.bboxLineDashSize = 3; // This and the color are usdview's.
    for (int i = 0; i < 3; ++i)
        params.bboxLineColor[i] = display.background[i] + (display.background[i] > 0.5f ? -0.6f : 0.6f);
    params.bboxLineColor[3] = 1;
    engine.SetRendererSetting(TfToken("domeLightCameraVisibility"), VtValue(display.dome_visible));
    params.colorCorrectionMode = HdxColorCorrectionTokens->disabled; // Keeps the output linear.
    // Always, with or without a selection: HdxColorizeSelectionTask 26.08 never finds one if its first image was drawn
    // without this.
    params.highlight = true;
    impl_->image = {frustum, {width, height}, params};
    const auto root = impl_->stage->GetPseudoRoot();
    if (const auto highlight = std::exchange(impl_->highlight, std::nullopt)) {
        engine.PrepareBatch(root, params); // The engine highlights only prims that it knows from the stage by then.
        engine.SetSelected(*highlight);
    }
    engine.Render(root, params);
    const auto color = engine.GetAovTexture(HdAovTokens->color);
    if (!color) throw std::runtime_error("Hydra produced no color output");
    return color;
}

void SceneRenderer::highlight(const SdfPathVector& paths) { impl_->highlight = paths; }

std::optional<Hit> SceneRenderer::pick(double x, double y) {
    if (!impl_->image || !(x >= 0 && x < 1 && y >= 0 && y < 1)) return {};
    const auto& [frustum, size, params] = *impl_->image;
    // As in usdview: what is nearest to the center of a frustum around the pixel.
    const auto around =
        frustum.ComputeNarrowedFrustum(GfVec2d(2 * x - 1, 1 - 2 * y), GfVec2d(1. / size[0], 1. / size[1]));
    UsdImagingGLEngine::IntersectionResultVector results;
    if (!impl_->engine.TestIntersection({HdxPickTokens->resolveNearestToCenter}, around.ComputeViewMatrix(),
                                        around.ComputeProjectionMatrix(), impl_->stage->GetPseudoRoot(), params,
                                        &results) ||
        results.empty())
        return {};
    return Hit{results.front().hitPrimPath, results.front().instancerContext};
}

bool SceneRenderer::converged() const { return impl_->engine.IsConverged(); }

VtDictionary SceneRenderer::statistics() const { return impl_->engine.GetRenderStats(); }

} // namespace kumiusd::hydra
