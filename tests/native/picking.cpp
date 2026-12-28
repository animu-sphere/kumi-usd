#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>

namespace kumiusd::native {

// A click selects what the scene shows there, which is then highlighted unless time passes. The information about a prim
// follows the pointer.
void check_picking(Application& app) {
    const pxr::SdfPath object("/World/Object"), ground("/World/Ground");
    const auto selects = [&](const pxr::SdfPathVector& paths) { return app.workbench.selection() == paths; };
    const auto aspect = double(app.request.extent.width) / app.request.extent.height;
    // At the first time code, the object is around x = -0.5 and y = 0.2 in the camera's plane.
    const auto u = (1 - 0.5 / aspect) / 2;
    const auto pixel = [&](double at_u, double at_v) {
        win32::Capture capture;
        expect(app.frame(&capture), "a highlight presents");
        return viewport_pixel(app, capture, at_u, at_v);
    };
    const auto highlighted = [&](const Color& color, double red, double green, double blue) {
        return close(color, highlighted_color(app, red, green, blue), 3);
    };
    const auto time = app.workbench.time();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::SetTime{0});
    app.settle();
    expect(app.frame(), "a still scene presents");
    click_scene(app, u, 0.4);
    expect(selects({object}), "a click selects what it hits");
    expect(highlighted(pixel(u, 0.4), 1, 0.3, 0.02) && close(pixel(0.5, 0.9), fixture_color(0, -0.8, 0)),
           "the selected prim is highlighted, and no other");
    click_scene(app, 0.5, 0.9, MK_SHIFT);
    expect(selects({object, ground}), "Shift adds what is in front, not what lies behind it");
    expect(highlighted(pixel(0.5, 0.9), 0.05, 0.4, 0.1), "all selected prims are highlighted");
    click_scene(app, u, 0.4, MK_CONTROL);
    expect(selects({ground}) && close(pixel(u, 0.4), fixture_color(-0.5, 0.2, 0)), "Control toggles");
    require(app.workbench, workbench::SetPlaying{true});
    expect(close(pixel(0.5, 0.9), fixture_color(0, -0.8, 0)), "nothing is highlighted while time passes");
    require(app.workbench, workbench::SetPlaying{false});
    expect(highlighted(pixel(0.5, 0.9), 0.05, 0.4, 0.1), "the highlight returns");

    // The highlight survives the prim's replacement.
    const auto stage = app.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->GetPrimAtPath(ground).SetInstanceable(true);
    app.settle();
    expect(highlighted(pixel(0.5, 0.9), 0.05, 0.4, 0.1), "a changed prim stays highlighted");
    stage->GetPrimAtPath(ground).ClearInstanceable();
    app.settle();
    click_scene(app, 0.5, 0.2, MK_SHIFT);
    expect(selects({ground}), "Shift keeps the selection on the background");
    click_scene(app, 0.5, 0.2);
    expect(selects({}), "a click on the background clears the selection");
    check_frame(app, initial_size);

    const auto move = [&](double at_u, double at_v) {
        const auto& content = app.request.content;
        SendMessageW(app.window.handle(), WM_MOUSEMOVE, 0,
                     MAKELPARAM(LONG((content.origin.x + at_u * content.size.width) * app.window.scale()),
                                LONG((content.origin.y + at_v * content.size.height) * app.window.scale())));
        app.dispatch_input();
        app.show_prim_info();
        return app.prim_info->read();
    };
    expect(move(u, 0.4).empty(), "nothing is told at first");
    press(app, 'I', {VK_SHIFT});
    expect(app.workbench.prim_info(), "Shift+I shows the information");
    expect(move(u, 0.4).starts_with("/World/Object (Mesh)") &&
               app.prim_info->read().find("/World/Materials/Orange") != std::string::npos,
           "the prim under the pointer is described");
    expect(app.frame() && app.runtime->semantic("prim-info"), "the information is in the view");
    expect(move(0.5, 0.2).empty(), "the background is not described");
    choose(app, "view-menus-display", "info");
    app.settle();
    expect(move(u, 0.4).empty() && !app.workbench.prim_info(), "the menu hides the information");
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    expect(app.frame(), "the scene presents after picking");
}

// Clicks on instances select by the mode of the Select menu.
void check_picking_instances(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-picking-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto root = directory / "root.usda";
    // From left to right: two point instances, and two native instances of a model that has a mesh.
    std::ofstream(root, std::ios::binary) << R"(#usda 1.0
def Camera "Camera"
{
    token projection = "orthographic"
    float horizontalAperture = 40
    float verticalAperture = 10
    float2 clippingRange = (1, 20)
    double3 xformOp:translate = (0, 0, 10)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
class "Model" (kind = "component")
{
    def Mesh "Shape"
    {
        int[] faceVertexCounts = [4]
        int[] faceVertexIndices = [0, 1, 2, 3]
        point3f[] points = [(-0.4, -0.4, 0), (0.4, -0.4, 0), (0.4, 0.4, 0), (-0.4, 0.4, 0)]
        uniform token subdivisionScheme = "none"
    }
}
def PointInstancer "Points"
{
    rel prototypes = </Points/Prototype>
    int[] protoIndices = [0, 0]
    point3f[] positions = [(-1.5, 0, 0), (-0.5, 0, 0)]
    def "Prototype" (references = </Model>) {}
}
def Xform "Third" (
    instanceable = true
    references = </Model>
)
{
    double3 xformOp:translate = (0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Xform "Fourth" (
    instanceable = true
    references = </Model>
)
{
    double3 xformOp:translate = (1.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
)";
    const auto name = root.u8string();
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    app.settle();
    expect(app.frame(), "a stage with instances presents");
    // The camera shows four units from left to right, and more from bottom to top.
    using Selection = std::pair<std::string, std::optional<int>>;
    const auto picks = [&](double x) {
        click_scene(app, (x + 2) / 4, 0.5);
        const auto& selection = app.workbench.selection();
        expect(selection.size() == 1, "a click selects one prim of the instances");
        const auto& instances = app.workbench.selected_instances();
        const auto found = instances.find(selection.front());
        return Selection{selection.front().GetString(),
                         found == instances.end() ? std::nullopt : std::optional(*found->second.begin())};
    };
    const auto check = [&](const char* mode, const std::array<Selection, 4>& expected) {
        choose(app, "view-menus-select", mode);
        app.settle();
        expect(app.frame(), "the scene presents after a choice of what to select");
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto actual = picks(double(i) - 1.5);
            expect(actual == expected[i], std::string("in the mode ") + mode + ", instance " + std::to_string(i) +
                                              " selects " + actual.first +
                                              (actual.second ? " " + std::to_string(*actual.second) : ""));
        }
    };
    check("instances", {Selection{"/Points", 0}, {"/Points", 1}, {"/Third", {}}, {"/Fourth", {}}});
    check("models", {Selection{"/Points/Prototype", {}}, {"/Points/Prototype", {}}, {"/Third", {}}, {"/Fourth", {}}});
    check("prototypes", {Selection{"/Points/Prototype/Shape", 0},
                         {"/Points/Prototype/Shape", 1},
                         {"/Third/Shape", {}},
                         {"/Fourth/Shape", {}}});
    check("prims", {Selection{"/Points", {}}, {"/Points", {}}, {"/Third", {}}, {"/Fourth", {}}});
    expect(app.frame(), "a highlighted instance presents");

    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

} // namespace kumiusd::native
