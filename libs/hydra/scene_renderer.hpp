#pragma once

#pragma warning(push, 0)
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/dictionary.h>
#include <pxr/imaging/hgi/texture.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <array>
#include <memory>

PXR_NAMESPACE_OPEN_SCOPE
class Hgi;
PXR_NAMESPACE_CLOSE_SCOPE

namespace kumiusd::hydra {

// Storm's plugin ID, the default renderer.
const pxr::TfToken& storm();

// Renders a stage through standard Hydra, with any renderer plugin OpenUSD finds, on a Hgi the caller owns. Knows no
// graphics API: the result is Hydra's own color output, on that Hgi's device.
class SceneRenderer {
public:
    // Linear color where the scene covers nothing.
    static constexpr std::array<float, 4> background{0.05f, 0.05f, 0.06f, 1};

    // Views the stage through the camera at `camera`, or, when the path is empty, through a free camera that frames
    // the whole stage. `renderer` is a plugin ID. Throws when the camera does not exist or the renderer is not
    // available; no other renderer takes its place. The Hgi outlives this object.
    SceneRenderer(pxr::Hgi&, pxr::UsdStageRefPtr, const pxr::SdfPath& camera = {},
                  const pxr::TfToken& renderer = storm());
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    // Renders one image and returns the color output: scene-linear, with its first row at the bottom of the view.
    // Hydra owns the texture and draws the next image into it, or replaces it when the size changes. Its commands
    // may still be queued in the Hgi, unsubmitted.
    pxr::HgiTextureHandle render(int width, int height, pxr::UsdTimeCode);

    // False while a progressive renderer would improve the image if render() were called again.
    bool converged() const;

    // What the renderer reports about its own work. Each renderer chooses its keys, and may report nothing.
    pxr::VtDictionary statistics() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace kumiusd::hydra
