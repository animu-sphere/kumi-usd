#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <ui/dispatch.hpp>
#pragma warning(push, 0)
#include <pxr/imaging/hio/image.h>
#pragma warning(pop)
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kumiusd::native {

namespace authoring = kumihimo::authoring;
using ui::take;

// What the menu over the view sets reaches the screen, and the image can be saved and copied.
void check_display(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-display-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto root = directory / "root.usda";
    // From left to right: a square of each purpose, and a turned one that subdivision rounds. A red light shines on them.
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
def Camera "Near"
{
    token projection = "orthographic"
    float horizontalAperture = 4
    float verticalAperture = 4
    float2 clippingRange = (1, 20)
    double3 xformOp:translate = (1.5, 0, 10)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
class "Square"
{
    int[] faceVertexCounts = [4]
    int[] faceVertexIndices = [0, 1, 2, 3]
    point3f[] points = [(-0.4, -0.4, 0), (0.4, -0.4, 0), (0.4, 0.4, 0), (-0.4, 0.4, 0)]
    float3[] extent = [(-0.4, -0.4, 0), (0.4, 0.4, 0)]
    color3f[] primvars:displayColor = [(0.5, 0.5, 0.5)]
    uniform token subdivisionScheme = "none"
}
def Mesh "Guide" (inherits = </Square>)
{
    uniform token purpose = "guide"
    double3 xformOp:translate = (-1.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Proxy" (inherits = </Square>)
{
    uniform token purpose = "proxy"
    double3 xformOp:translate = (-0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Render" (inherits = </Square>)
{
    uniform token purpose = "render"
    double3 xformOp:translate = (0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Round" (inherits = </Square>)
{
    uniform token subdivisionScheme = "catmullClark"
    uniform token interpolateBoundary = "edgeOnly"
    double3 xformOp:translate = (1.5, 0, 0)
    double xformOp:rotateZ = 20
    uniform token[] xformOpOrder = ["xformOp:translate", "xformOp:rotateZ"]
}
def DistantLight "Light"
{
    color3f inputs:color = (1, 0, 0)
    float inputs:intensity = 15000
}
)";
    const auto name = root.u8string();
    const auto playing = app.workbench.playing();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    const auto image = [&] {
        app.settle();
        app.frame();
        for (int i = 0; i < 30 && app.changed; ++i) app.frame();
        expect(!app.changed, "a still view converges before its image is read");
        auto read = app.viewport.read();
        expect(bool(read), "the view has an image");
        return std::move(*read);
    };
    // Where the camera shows a position: four units from left to right.
    const auto at = [](const win32::Capture& capture, double x, double y) {
        const auto [width, height] = capture.extent;
        const auto column = std::size_t((x + 2) / 4 * width), row = std::size_t(height / 2. - y / 4 * width);
        const auto* bytes = &capture.pixels[(row * width + column) * 4];
        return Color{bytes[0], bytes[1], bytes[2]};
    };
    const auto of = [&](workbench::Background value) {
        const auto color = workbench::color(value);
        return encode_srgb(color[0], color[1], color[2]);
    };
    const auto choose_in = [&](const std::string& menu, const std::string& submenu, const std::string& item) {
        click(app, "view-menus-" + menu);
        app.dispatch_input();
        click(app, "view-menus-" + menu + "-menu-item-" + submenu);
        app.dispatch_input();
        expect(app.frame(), "an open submenu presents");
        click(app, "view-menus-" + menu + "-menu-item-" + submenu + "-menu-item-" + item);
        app.dispatch_input();
        expect(app.view_menu->open_menu().empty(), "a chosen item of a submenu closes the menu");
    };
    using workbench::Background;
    const auto dark = of(Background::dark_grey);
    constexpr double guide = -1.5, proxy = -0.5, render = 0.5, round = 1.5;

    const auto first = image();
    expect(close(at(first, guide, 0), dark) && close(at(first, render, 0), dark) &&
               !close(at(first, proxy, 0), dark, 20) && !close(at(first, round, 0), dark, 20),
           "guides and render prims are hidden at first");
    choose_in("display", "purposes", "guide");
    choose_in("display", "purposes", "render");
    choose_in("display", "purposes", "proxy");
    auto now = image();
    expect(!close(at(now, guide, 0), dark, 20) && !close(at(now, render, 0), dark, 20) &&
               close(at(now, proxy, 0), dark),
           "the menu chooses the purposes");
    require(app.workbench, workbench::ShowPurposes{});

    // The lights: red from the stage, white at the camera, and around everything.
    const auto lit = [&](workbench::Lights lights) {
        require(app.workbench, workbench::SetLights{lights});
        return image();
    };
    const auto red = [&](const Color& color) { return color[0] > color[1] + 30 && color[0] > color[2] + 30; };
    const auto grey = [](const Color& color) {
        return std::abs(color[0] - color[1]) < 3 && std::abs(color[1] - color[2]) < 3;
    };
    expect(red(at(lit({true, false}), proxy, 0)), "the stage's light is on");
    auto color = at(lit({false, true}), proxy, 0);
    expect(grey(color) && color[0] > 90, "the camera's light is on alone");
    expect(at(lit({false, false}), proxy, 0)[0] < 12, "without a light, it is dark");
    now = lit({false, false, true, true});
    expect(at(now, proxy, 0)[0] > 60 && !close(at(now, guide, 0), dark, 10), "a dome light shows its texture");
    now = lit({false, false, true, false});
    expect(at(now, proxy, 0)[0] > 60 && close(at(now, guide, 0), dark), "a dome light hides its texture");
    require(app.workbench, workbench::SetLights{});

    // The shading modes, by their keys.
    const auto differ = [](const win32::Capture& a, const win32::Capture& b) {
        std::size_t count = 0;
        for (std::size_t i = 0; i < a.pixels.size(); ++i) count += std::abs(int(a.pixels[i]) - int(b.pixels[i])) > 2;
        return count;
    };
    require(app.workbench, workbench::ShowPurposes{{.proxy = false}});
    require(app.workbench, workbench::SelectPrims{});
    const auto smooth = image();
    std::vector<win32::Capture> lines;
    for (const char key : {'0', '4'}) {
        press(app, key, {VK_CONTROL});
        expect(app.workbench.display().shading ==
                   (key == '0' ? workbench::Shading::wireframe : workbench::Shading::points),
               "the keys for lines and points arrive");
        lines.push_back(image());
        expect(close(at(lines.back(), round, 0), dark), "lines and points leave the faces out");
        bool drawn = false;
        for (std::size_t i = 0; i < lines.back().pixels.size(); i += 4)
            drawn |= !close({lines.back().pixels[i], lines.back().pixels[i + 1], lines.back().pixels[i + 2]}, dark, 4);
        expect(drawn, "lines and points are drawn");
    }
    expect(differ(lines[0], lines[1]) > 0, "lines are not points");
    press(app, '1', {VK_CONTROL});
    now = image();
    expect(close(at(now, round, 0), at(smooth, round, 0)) && differ(now, smooth) > 0, "lines are drawn on the faces");
    press(app, '6', {VK_CONTROL});
    now = image();
    expect(close(at(now, round, 0), encode_srgb(0.5, 0.5, 0.5), 2), "the geometry alone has its color, without light");
    choose_in("display", "shading", "smooth");
    expect(differ(image(), smooth) == 0, "the menu returns to smooth shading");

    // Finer division rounds the corner off.
    const double x = round + 0.215, y = 0.461;
    expect(!close(at(smooth, x, y), dark, 20), "a low complexity leaves the corner");
    choose_in("display", "complexity", "very_high");
    now = image();
    expect(close(at(now, x, y), dark) && !close(at(now, round, 0), dark, 20), "a high complexity rounds the corner");
    press(app, VK_OEM_MINUS, {VK_CONTROL});
    expect(app.workbench.display().complexity == workbench::Complexity::high, "Ctrl+- lowers the complexity");
    press(app, VK_ADD, {VK_CONTROL}); // Names the same key in every layout.
    expect(app.workbench.display().complexity == workbench::Complexity::very_high, "Ctrl++ raises the complexity");
    choose_in("display", "complexity", "low");

    for (const auto& [key, value] : {std::pair{"black", Background::black},
                                     {"white", Background::white},
                                     {"light_grey", Background::light_grey}}) {
        choose_in("display", "background", key);
        expect(close(at(image(), guide, 0), of(value)), std::string("the background is ") + key);
    }
    choose_in("display", "background", "dark_grey");

    // OpenUSD 26.08 draws the boxes only with Storm: HdxBoundingBoxTask needs the state of Storm's render pass.
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/Round")}});
    const auto boxed = image();
    press(app, 'B', {VK_CONTROL});
    const auto plain = image();
    expect((differ(boxed, plain) > 0) == (app.renderer == hydra::storm()), "Ctrl+B hides the bounding boxes");
    press(app, 'B', {VK_CONTROL});
    require(app.workbench, workbench::SelectPrims{});

    const auto wide = image();
    choose_in("camera", "cameras", "/Near");
    now = image();
    expect(app.workbench.scene_camera() == pxr::SdfPath("/Near") && !close(at(now, 0, 0.2), dark, 20),
           "the menu chooses a camera");
    choose_in("camera", "cameras", "free");
    expect(app.workbench.scene_camera().IsEmpty() && close(at(image(), 0, 0.2), at(now, 0, 0.2)),
           "the free camera keeps the view");
    choose_in("camera", "cameras", "/Camera");
    expect(differ(image(), wide) == 0, "the first camera shows the same again");

    // The image is what the view shows, without the UI, and goes where the person says.
    std::filesystem::path suggested, target = directory / L"\u753b\u50cf.png";
    const auto choose_image = std::exchange(app.choose_image, [&](const std::filesystem::path& suggestion) {
        suggested = suggestion;
        return std::optional(target);
    });
    choose(app, "view-menus-camera", "save");
    expect(suggested == (directory / "root_Camera_0000.png").make_preferred(), "a name is suggested for the image");
    const auto target_name = target.u8string();
    const auto file = pxr::HioImage::OpenForReading(std::string(target_name.begin(), target_name.end()));
    expect(file && file->GetWidth() == int(wide.extent.width) && file->GetHeight() == int(wide.extent.height) &&
               file->GetFormat() == pxr::HioFormatUNorm8Vec3srgb,
           "an image is saved");
    win32::Capture saved{wide.extent, std::vector<std::uint8_t>(wide.pixels.size(), 255)};
    std::vector<std::uint8_t> packed(wide.pixels.size() / 4 * 3);
    pxr::HioImage::StorageSpec storage;
    storage.width = file->GetWidth();
    storage.height = file->GetHeight();
    storage.depth = 1;
    storage.format = file->GetFormat();
    storage.data = packed.data();
    expect(file->Read(storage), "the saved image can be read");
    for (std::size_t i = 0; i < packed.size(); ++i) saved.pixels[i / 3 * 4 + i % 3] = packed[i];
    expect(saved.pixels == wide.pixels, "the saved image is the one in the view");
    win32::Capture window;
    expect(app.frame(&window), "the view presents after its image was read");
    expect(close(viewport_pixel(app, window, (round + 2) / 4, 0.5), at(wide, round, 0)),
           "the image has the view's colors");

    // Every pixel shows its own pixel of the image, wherever the panes end. Lines would show a lost row.
    press(app, '1', {VK_CONTROL});
    const auto height = app.top_height->read();
    for (const float part : {0.f, 0.25f, 0.5f, 0.75f}) {
        take(app.runtime->update([&](authoring::Change& change) { change.set(*app.top_height, height + part); }));
        expect(app.frame(), "the panes move");
        const auto drawn = image();
        expect(app.frame(&window), "the moved panes present");
        const auto& content = app.request.content;
        const auto scale = app.window.scale();
        const auto left = std::lround(content.origin.x * scale), top = std::lround(content.origin.y * scale);
        const auto right = std::lround((content.origin.x + content.size.width) * scale),
                   bottom = std::lround((content.origin.y + content.size.height) * scale);
        std::size_t wrong = 0;
        for (auto row = top; row < bottom; ++row)
            for (auto column = left; column < right; ++column) {
                const auto* shown = &window.pixels[(std::size_t(row) * window.extent.width + column) * 4];
                const auto* own = &drawn.pixels[(std::size_t(row - top) * drawn.extent.width + (column - left)) * 4];
                wrong += !close({shown[0], shown[1], shown[2]}, {own[0], own[1], own[2]});
            }
        expect(wrong == 0, std::to_string(wrong) + " pixels show another one of the image, with a height of " +
                               std::to_string(content.size.height));
    }
    take(app.runtime->update([&](authoring::Change& change) { change.set(*app.top_height, height); }));
    press(app, '2', {VK_CONTROL});
    expect(app.frame(), "the panes move back");

    target = directory / "missing" / "image.png";
    choose(app, "view-menus-camera", "save");
    expect(!app.message->read().empty(), "an image that cannot be saved is told");
    app.choose_image = choose_image;
    std::optional<win32::Capture> copied;
    const auto copy_image = std::exchange(app.copy_image, [&](const win32::Capture& capture) { copied = capture; });
    choose(app, "view-menus-camera", "copy");
    expect(copied && copied->pixels == wide.pixels && app.message->read().empty(), "the image is copied");
    app.copy_image = copy_image;

    require(app.workbench, workbench::ShowPurposes{});
    expect(app.workbench.display() == workbench::DisplaySettings{.heads_up = without_heads_up.heads_up},
           "the settings are as at first");
    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

} // namespace kumiusd::native
