#pragma once

#pragma warning(push, 0)
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/tf/token.h>
#pragma warning(pop)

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

enum class Background { black, dark_grey, light_grey, white };
pxr::GfVec4f color(Background); // Linear.

// How the view shows any stage. The defaults are usdview's.
struct DisplaySettings {
    Shading shading = Shading::smooth;
    Complexity complexity = Complexity::low;
    Purposes purposes;
    Lights lights;
    BoundingBoxes boxes;
    Background background = Background::dark_grey;
    HeadsUp heads_up;
    pxr::TfToken output{"color"}; // Which of the renderer's outputs (AOVs) to show.
    bool operator==(const DisplaySettings&) const = default;
};

} // namespace kumiusd::workbench
