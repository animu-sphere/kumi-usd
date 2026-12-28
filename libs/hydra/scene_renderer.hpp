#pragma once

#pragma warning(push, 0)
#include <pxr/base/gf/bbox3d.h>
#include <pxr/base/gf/camera.h>
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/dictionary.h>
#include <pxr/base/vt/value.h>
#include <pxr/imaging/hgi/texture.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_OPEN_SCOPE
class Hgi;
PXR_NAMESPACE_CLOSE_SCOPE

namespace kumiusd::hydra {

// Storm's plugin ID, the default renderer.
const pxr::TfToken& storm();

// The name of a renderer plugin for people, or its ID if it has none.
std::string display_name(const pxr::TfToken& renderer);

// The IDs of the renderer plugins that OpenUSD finds. One of them can still turn out not to work here.
pxr::TfTokenVector renderers();

// What to render a stage from.
struct View {
    pxr::GfCamera camera;
    // The camera prim that `camera` was read from, if any. The renderer then reads the prim itself, with what a GfCamera
    // leaves out, such as exposure.
    pxr::SdfPath prim = {};

    bool operator==(const View&) const = default;
};

// What of the surfaces to draw. Those of the last three ignore materials.
enum class DrawMode {
    points,
    wireframe,
    wireframe_on_surface,
    flat,
    smooth,
    geometry,        // Without light.
    geometry_flat,   // Lit, with one normal for each face.
    geometry_smooth, // Lit.
};

// How to render a stage. A renderer can ignore any of it.
struct Display {
    DrawMode mode = DrawMode::smooth;
    float complexity = 1; // How finely to divide curved surfaces, up to 2.
    // Prims to draw by their purpose, besides those without one.
    bool guides = false, proxies = true, renders = false;
    bool scene_lights = true; // The stage's own.
    // Lights in addition, but not in modes that take none: one at the camera, and a dome.
    bool camera_light = true, dome_light = false;
    bool dome_visible = true;            // As the background, for domes with a texture.
    pxr::GfVec4f background{0, 0, 0, 1}; // Linear color where the scene covers nothing.
    std::vector<pxr::GfBBox3d> boxes;    // To draw with dashed lines that stand out from the background.
    // The renderer's output (AOV) to show. Boxes, highlights and the background are only drawn in color.
    pxr::TfToken output{"color"};
};

// One of a renderer's own settings, whose key and name it chooses. The values are of one type: a flag, a whole number,
// a float or a string.
struct Setting {
    pxr::TfToken key;
    std::string name;
    pxr::VtValue initial; // What a new SceneRenderer has.
    pxr::VtValue value;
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
    // `renderer` is a plugin ID. Throws when it is not available; no other renderer takes its place. The Hgi outlives
    // this object. Reads the stage only with the first image or pick.
    SceneRenderer(pxr::Hgi&, pxr::UsdStageRefPtr, const pxr::TfToken& renderer = storm());
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    // Renders one image that shows all of the view, and more in one direction if their shapes differ. Returns the output
    // to show, with its first row at the bottom of the view. Color is scene-linear. For the others, OpenUSD makes
    // colors that are to be shown as they are, and for the depth it reads the image back in every frame.
    // Hydra owns the texture and draws the next image into it, or replaces it when the size changes. Its commands
    // may still be queued in the Hgi, unsubmitted.
    pxr::HgiTextureHandle render(int width, int height, pxr::UsdTimeCode, const View&, const Display&);

    // The outputs that render() can show, starting with color.
    pxr::TfTokenVector outputs() const;
    // The renderer's settings, without the visibility of domes, which render() sets.
    std::vector<Setting> settings() const;
    // Converts the value to the type of the setting. False if the renderer has another value afterwards.
    bool set(const pxr::TfToken& key, const pxr::VtValue&);

    // Whether the renderer draws in the background, and can be told to wait or to end that. The others return false if
    // it did not do it.
    bool can_pause() const;
    bool can_stop() const;
    bool pause(bool);
    bool stop(bool);

    // Highlights these prims and what is below them in the images to come, instead of the former ones. Call it again after
    // a change of the stage that can have replaced one of them.
    void highlight(const pxr::SdfPathVector&);

    // What the last image shows at a position in it, from 0 to 1 and from its upper left corner. Nothing where it shows
    // the background, or before the first image. Waits for the GPU: Storm draws the surroundings of the point again, and
    // other renderers read back the IDs and depth of the whole image.
    std::optional<Hit> pick(double x, double y);
    // Whether pick() can tell what the last image shows. Renderers other than Storm have what it needs only with color.
    bool can_pick() const;

    // False while a progressive renderer would improve the image if render() were called again.
    bool converged() const;

    // What the renderer reports about its own work. Each renderer chooses its keys, and may report nothing.
    pxr::VtDictionary statistics() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace kumiusd::hydra
