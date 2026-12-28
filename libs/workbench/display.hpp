#pragma once

#pragma warning(push, 0)
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/tf/token.h>
#pragma warning(pop)
#include <optional>

namespace kumiusd::workbench {

// usdview's shading modes, except for its Hidden Surface Wireframe, which it draws with OpenGL itself.
enum class Shading { wireframe, wireframe_on_surface, smooth, flat, points, geometry, geometry_smooth, geometry_flat };

// How finely curved surfaces are divided.
enum class Complexity { low, medium, high, very_high };
float refinement(Complexity); // As OpenUSD's renderers take it, from 1.

// The prims to draw, besides those without a purpose.
struct Purposes {
    bool guide = false, proxy = true, render = false;
    bool operator==(const Purposes&) const = default;
};
pxr::TfTokenVector tokens(const Purposes&); // With the default one.

struct Lights {
    bool scene = true;        // Those of the stage.
    bool camera = true;       // One at the camera.
    bool dome = false;        // One around everything, without a texture of the stage.
    bool dome_visible = true; // Whether a dome's texture is also the background.
    bool operator==(const Lights&) const = default;
};

// Around the selected prims.
struct BoundingBoxes {
    bool shown = true;
    bool aligned = true;  // With the axes of the stage.
    bool oriented = true; // With those of the prim.
    bool during_playback = false;
    bool operator==(const BoundingBoxes&) const = default;
};

// What is told over the view, besides the renderer, which is always named while anything is shown.
struct HeadsUp {
    bool shown = true;
    bool performance = true; // Times of the frames.
    bool camera = true;      // With the complexity.
    bool gpu = false;        // Its times and memory.
    bool subtree = false;    // Counts of what is selected, which are slow on a large stage.
    bool operator==(const HeadsUp&) const = default;
};

constexpr double least_aspect = 0.01, greatest_aspect = 100; // Width by height.

// What covers the view beside what the camera sees.
enum class CameraMask { none, partial, full };

// What is drawn around the camera's part of the view. Only for a camera with an aspect ratio of its own: a camera prim, or
// a free camera whose aspect ratio is locked.
struct CameraGuides {
    CameraMask mask = CameraMask::none;
    bool frame = false;                                     // A line around it.
    bool reticles_inside = false, reticles_outside = false; // Marks along its edges.
    bool operator==(const CameraGuides&) const = default;
};

enum class Background { black, dark_grey, light_grey, white };
pxr::GfVec4f color(Background); // Linear.

// What a free camera leaves out because it is too near or too far. Camera prims have their own planes.
struct Clipping {
    bool automatic =
        true; // Planes that keep the stage in view. Otherwise they are usdview's fixed ones, 1 and 2,000,000.
    std::optional<double> near_plane = {}, far_plane = {}; // Instead of these, as distances in stage units.
    bool operator==(const Clipping&) const = default;
};
constexpr double nearest_plane = 1e-6, farthest_plane = 1e12;

// What a free camera sees from bottom to top, in degrees.
constexpr double default_fov = 60, least_fov = 0.1, greatest_fov = 179;

// How the view shows any stage. The defaults are usdview's, except that it does not choose clipping planes at first.
struct DisplaySettings {
    Shading shading = Shading::smooth;
    Complexity complexity = Complexity::low;
    Purposes purposes;
    Lights lights;
    BoundingBoxes boxes;
    Background background = Background::dark_grey;
    HeadsUp heads_up;
    Clipping clipping;
    double fov = default_fov;     // Of a free camera that does not take over from a camera prim.
    std::optional<double> aspect; // To which the free camera's aspect ratio is locked.
    CameraGuides guides;
    pxr::TfToken output{"color"}; // Which of the renderer's outputs (AOVs) to show.
    bool operator==(const DisplaySettings&) const = default;
};

} // namespace kumiusd::workbench
