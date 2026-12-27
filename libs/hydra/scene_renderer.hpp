#pragma once

#pragma warning(push, 0)
#include <pxr/base/gf/camera.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/dictionary.h>
#include <pxr/imaging/hgi/texture.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <array>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

PXR_NAMESPACE_OPEN_SCOPE
class Hgi;
PXR_NAMESPACE_CLOSE_SCOPE

namespace kumiusd::hydra {

// Storm's plugin ID, the default renderer.
const pxr::TfToken& storm();

// What to render a stage from.
struct View {
    pxr::GfCamera camera;
    // The camera prim that `camera` was read from, if any. The renderer then reads the prim itself, with what a GfCamera
    // leaves out, such as exposure.
    pxr::SdfPath prim = {};

    bool operator==(const View&) const = default;
};

// What a view shows at a point.
struct Hit {
    pxr::SdfPath prim; // The one that draws. In a native instance, its path there and not in the prototype.
    // The point instancers that draw it, from the outermost to the innermost, with the index of the instance in each.
    std::vector<std::pair<pxr::SdfPath, int>> instancers;
};

// Renders a stage through standard Hydra, with any renderer plugin OpenUSD finds, on a Hgi the caller owns. Knows no
// graphics API: the result is Hydra's own color output, on that Hgi's device.
class SceneRenderer {
public:
    // Linear color where the scene covers nothing.
    static constexpr std::array<float, 4> background{0.05f, 0.05f, 0.06f, 1};

    // `renderer` is a plugin ID. Throws when it is not available; no other renderer takes its place. The Hgi outlives
    // this object.
    SceneRenderer(pxr::Hgi&, pxr::UsdStageRefPtr, const pxr::TfToken& renderer = storm());
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    // Renders one image that shows all of the view, and more in one direction if their shapes differ. Returns the color
    // output: scene-linear, with its first row at the bottom of the view.
    // Hydra owns the texture and draws the next image into it, or replaces it when the size changes. Its commands
    // may still be queued in the Hgi, unsubmitted.
    pxr::HgiTextureHandle render(int width, int height, pxr::UsdTimeCode, const View&);

    // Highlights these prims and what is below them in the images to come, instead of the former ones. Call it again after
    // a change of the stage that can have replaced one of them.
    void highlight(const pxr::SdfPathVector&);

    // What the last image shows at a position in it, from 0 to 1 and from its upper left corner. Nothing where it shows
    // the background, or before the first image. Waits for the GPU: Storm draws the surroundings of the point again, and
    // other renderers read back the IDs and depth of the whole image.
    std::optional<Hit> pick(double x, double y);

    // False while a progressive renderer would improve the image if render() were called again.
    bool converged() const;

    // What the renderer reports about its own work. Each renderer chooses its keys, and may report nothing.
    pxr::VtDictionary statistics() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace kumiusd::hydra
