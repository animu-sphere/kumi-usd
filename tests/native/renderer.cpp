#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "native.hpp"
#include "pixels.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <ui/dispatch.hpp>

namespace kumiusd::native {

using ui::take;

// The renderer's outputs reach the screen as OpenUSD colors them, and its settings change the image.
void check_renderer(Application& app, const Options& options) {
    const bool storm = app.renderer == hydra::storm();
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-renderer-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto root = directory / "root.usda";
    // Two squares, the right one halfway to the camera, which sees depths from 0 to 20.
    std::ofstream(root, std::ios::binary) << R"(#usda 1.0
def Camera "Camera"
{
    token projection = "orthographic"
    float horizontalAperture = 20
    float verticalAperture = 20
    float2 clippingRange = (0, 20)
    double3 xformOp:translate = (0, 0, 10)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
class "Square"
{
    int[] faceVertexCounts = [4]
    int[] faceVertexIndices = [0, 1, 2, 3]
    point3f[] points = [(-0.3, -0.3, 0), (0.3, -0.3, 0), (0.3, 0.3, 0), (-0.3, 0.3, 0)]
    float3[] extent = [(-0.3, -0.3, 0), (0.3, 0.3, 0)]
    color3f[] primvars:displayColor = [(0.1, 0.1, 0.1)]
    uniform token subdivisionScheme = "none"
}
def Mesh "Far" (inherits = </Square>)
{
    double3 xformOp:translate = (-0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Near" (inherits = </Square>)
{
    double3 xformOp:translate = (0.5, 0, 5)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
)";
    const auto name = root.u8string();
    const auto playing = app.workbench.playing();
    const pxr::SdfPath far_square("/Far"), near_square("/Near");
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    app.settle();
    // Where the camera shows a position: two units from top to bottom.
    const auto at = [](const win32::Capture& capture, double x, double y) {
        const auto [width, height] = capture.extent;
        const auto column = std::size_t(width / 2. + x * height / 2), row = std::size_t(height / 2. - y * height / 2);
        const auto* bytes = &capture.pixels[(row * width + column) * 4];
        return Color{bytes[0], bytes[1], bytes[2]};
    };
    const std::string menu = "view-menus-renderer";
    const auto color = still_image(app);

    // The depth from the nearest to the farthest point as a grey, not encoded: 5/20, 10/20 and 1.
    choose(app, menu, "outputs", "depth");
    auto image = still_image(app);
    const auto grey = [](int value) { return Color{std::uint8_t(value), std::uint8_t(value), std::uint8_t(value)}; };
    std::cout << "Depth: " << int(at(image, 0.5, 0)[0]) << ' ' << int(at(image, -0.5, 0)[0]) << ' '
              << int(at(image, 0, 0.8)[0]) << '\n';
    expect(close(at(image, 0.5, 0), grey(0)) && close(at(image, -0.5, 0), grey(85)) &&
               close(at(image, 0, 0.8), grey(255)),
           "the depth is shown");
    require(app.workbench, workbench::ShowHeadsUp{});
    app.settle();
    expect(app.frame() && take(app.runtime->semantic("hud-renderer")).name.ends_with("\nAOV: depth"),
           "the heads-up display names the output");
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SelectPrims{{far_square}});
    app.settle();
    expect(app.frame(), "a selection presents without color");
    // Renderers other than Storm have nothing to pick from, and a click then keeps the selection.
    expect(app.viewport.can_pick() == storm, "only Storm picks without color");
    click_scene(app, 0.5 + 0.25 * app.request.extent.height / app.request.extent.width, 0.5);
    expect(app.workbench.selection() == pxr::SdfPathVector{storm ? near_square : far_square},
           "a click selects only what is known to be there");
    require(app.workbench, workbench::SelectPrims{});

    // IDs have the colors that OpenUSD gives them.
    choose(app, menu, "outputs", "primId");
    image = still_image(app);
    const auto id_color = [](int id) {
        const auto bits = std::int32_t(std::uint32_t(id) * 11629091u);
        const auto mixed = std::int32_t(std::uint32_t(bits) << 8) >> 8 ^ bits >> 24;
        return Color{std::uint8_t(mixed), std::uint8_t(mixed >> 8), std::uint8_t(mixed >> 16)};
    };
    const auto id_at = [&](double x, double y) {
        for (int id = -1; id < 1000; ++id)
            if (at(image, x, y) == id_color(id)) return id;
        return -2;
    };
    std::cout << "IDs: " << id_at(0, 0.8) << ' ' << id_at(-0.5, 0) << ' ' << id_at(0.5, 0) << '\n';
    expect(id_at(0, 0.8) == -1 && id_at(-0.5, 0) >= 0 && id_at(0.5, 0) >= 0 && id_at(-0.5, 0) != id_at(0.5, 0),
           "the IDs are shown");
    // Merlin's normals have their axes as colors, from -1 to 1. Both squares face along Z, and the background has none.
    if (!storm) {
        choose(app, menu, "outputs", "normal");
        app.settle();
        expect(app.frame(), "the normals present");
        const auto transfers = merlin_transfers(app);
        for (int i = 0; i < 10; ++i) expect(app.frame(), "the normals present again");
        const auto after = merlin_transfers(app);
        expect(after.mode == "gpu-copy" && after.copies > transfers.copies && after.cpu == transfers.cpu,
               "Merlin's normals do not pass through the CPU");
        image = still_image(app);
        const Color facing{128, 128, 255};
        expect(close(at(image, -0.5, 0), facing) && close(at(image, 0.5, 0), facing) &&
                   close(at(image, 0, 0.8), grey(128)),
               "the normals are shown");
    }
    // The others at least present. A resize replaces their images too.
    for (const auto& output : app.workbench.renderer()->outputs()) {
        require(app.workbench, workbench::ShowOutput{output});
        still_image(app);
        std::cout << "Output: " << output << '\n';
    }
    require(app.workbench, workbench::ShowOutput{pxr::TfToken("depth")});
    for (const VkExtent2D size : {VkExtent2D{800, 600}, initial_size}) {
        resize(app, size);
        expect(close(at(still_image(app), -0.5, 0), grey(85)), "the depth follows the window's size");
    }
    choose(app, menu, "outputs", "color");
    expect(still_image(app).pixels == color.pixels, "color returns");
    expect_no_errors(app, "with other outputs");

    // Neither Storm nor Merlin draws in the background.
    press(app, 'P', {VK_CONTROL});
    press(app, VK_OEM_5, {VK_CONTROL});
    expect(!app.workbench.renderer()->can_pause() && !app.workbench.renderer()->can_stop() &&
               !app.workbench.renderer()->paused() && !app.workbench.renderer()->stopped(),
           "a renderer that cannot be paused goes on");

    // A flag in the menu, and a number in the dialog.
    const auto close_dialog = [&](const char* button) {
        click(app, button);
        app.dispatch_input();
        expect(app.renderer_dialog->is_open() == (std::string_view(button) == "renderer-apply"),
               "the dialog closes when it should");
        app.settle();
    };
    const std::string flag = storm ? "Enable Tiny Prim Culling" : "GPU Gaussian execution";
    const auto before = renderer_setting(app, flag).first;
    for (const auto& setting : app.workbench.renderer()->settings())
        if (setting.name == flag) choose(app, menu, "settings", setting.key.GetString());
    expect(renderer_setting(app, flag).first != before, "the menu changes a setting");
    choose(app, menu, "settings", "more");
    expect(app.frame(), "the dialog presents");
    const std::string number = storm ? "Maximum number of lights" : "Forward exposure (EV)";
    const auto initial = renderer_setting(app, number).first;
    type_setting(app, number, L"1");
    close_dialog("renderer-apply");
    expect(renderer_setting(app, number).first == (storm ? workbench::SettingValue(1) : workbench::SettingValue(1.f)),
           "the dialog changes a setting");
    if (!storm) {
        // One EV more doubles the light.
        const auto linear = [](int value) { return std::pow((value / 255. + 0.055) / 1.055, 2.4); };
        const auto lit = still_image(app);
        const auto ratio = linear(at(lit, -0.5, 0)[0]) / linear(at(color, -0.5, 0)[0]);
        expect(std::abs(ratio - 2) < 0.1, "a setting changes the image");
        // Merlin keeps what it had, and the person is told.
        type_setting(app, "Forward debug view", L"nothing such");
        close_dialog("renderer-apply");
        expect(renderer_setting(app, "Forward debug view").first == workbench::SettingValue(std::string("none")) &&
                   app.message->read().find("Forward debug view") != std::string::npos,
               "a value that the renderer refuses is reported");
        app.hgi.take_errors(); // Merlin's warning about it.
    }
    // Another stage keeps them.
    require(app.workbench, workbench::ReopenStage{});
    app.settle();
    expect(app.frame() && renderer_setting(app, number).first != initial && renderer_setting(app, flag).first != before,
           "the next stage has the same settings");
    click(app, "renderer-defaults");
    app.dispatch_input();
    close_dialog("renderer-accept");
    expect(renderer_setting(app, number).first == initial && renderer_setting(app, flag).first == before,
           "the dialog restores the defaults");
    expect(still_image(app).pixels == color.pixels, "the defaults restore the image");
    expect_no_errors(app, "with other settings");

    require(app.workbench, workbench::OpenStage{options.stage, options.camera});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    app.show_time();
    expect(app.frame(), "the former stage presents again");
    std::filesystem::remove_all(directory);
}

// Another renderer takes over in the open window, and the first one comes back as it was. One that does not work changes
// nothing. The test renderer is always there, and Merlin if it is installed.
void check_switching(Application& app) {
    const auto own = app.viewport.id();
    const pxr::TfToken test("KumiTestRendererPlugin"), broken("KumiUnsupportedRendererPlugin"),
        merlin("HdMerlinRendererPlugin");
    const std::string menu = "view-menus-renderer";
    const auto choices = app.workbench.renderer()->choices();
    const auto has = [&](const pxr::TfToken& id) {
        return std::ranges::count(choices, id, &workbench::RendererChoice::id) == 1;
    };
    expect(has(own) && has(test) && has(broken), "the renderers are listed");
    const auto playing = app.workbench.playing();
    const auto selection = app.workbench.selection();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
    // A setting that must survive, and an output that the next renderer does not have.
    const std::string flag = own == hydra::storm() ? "Enable Tiny Prim Culling" : "GPU Gaussian execution";
    const auto initial = std::get<bool>(renderer_setting(app, flag).first);
    for (const auto& setting : app.workbench.renderer()->settings())
        if (setting.name == flag) require(app.workbench, workbench::SetRendererSettings{{{setting.key, !initial}}});
    const auto before = still_image(app);
    require(app.workbench, workbench::ShowOutput{pxr::TfToken("depth")});
    app.settle();
    for (int i = 0; i < 3; ++i) app.frame(); // Some of them are still in flight.

    choose(app, menu, test.GetString());
    expect(app.viewport.id() == test && app.workbench.display().output == "color" && app.message->read().empty(),
           "a menu switches the renderer, which shows color");
    // Until it has drawn, nobody can take the former image for its own.
    expect(!app.viewport.can_pick() && !app.viewport.read() && !app.observer.session()->state.frame,
           "another renderer has no image at first");
    expect(app.frame(), "another renderer presents");
    const auto image = app.viewport.read();
    const auto grey = encode_srgb(1 / 40., 1 / 40., 1 / 40.);
    expect(image && close(Color{image->pixels[0], image->pixels[1], image->pixels[2]}, grey),
           "the image is of the other renderer");
    const auto session = app.observer.session();
    expect(app.observer.presentation()->renderer == test && session->renderer->id == test &&
               session->renderer->settings == app.workbench.renderer()->settings(),
           "observations name the renderer in use");
    require(app.workbench, workbench::ShowHeadsUp{});
    app.settle();
    expect(app.frame() && take(app.runtime->semantic("hud-renderer")).name.starts_with("Hydra: Test Renderer\n"),
           "the heads-up display names the renderer in use");
    require(app.workbench, without_heads_up);
    app.settle();
    // The dialog has the settings of this one.
    choose(app, menu, "settings", "more");
    expect(app.frame(), "the dialog of another renderer presents");
    type_setting(app, "Whole number", L"-12");
    click(app, "renderer-accept");
    app.dispatch_input();
    expect(renderer_setting(app, "Whole number").first == workbench::SettingValue(-12),
           "the dialog changes the settings of the renderer in use");
    expect_no_errors(app, "with another renderer");

    // It does not start, and the one in use goes on with the image that it has.
    const auto instances = app.viewport.instances();
    choose(app, menu, broken.GetString());
    expect(app.viewport.id() == test && app.viewport.instances() == instances &&
               app.message->read().find(broken.GetString()) != std::string::npos,
           "a renderer that does not start is reported");
    expect(!app.hgi.take_errors().empty(), "OpenUSD says why it did not start");
    expect(app.frame() && app.changed && app.viewport.can_pick(), "the former renderer goes on");

    if (own == hydra::storm() && has(merlin)) {
        require(app.workbench, workbench::SelectPrims{});
        choose(app, menu, merlin.GetString());
        expect(app.viewport.id() == merlin, "Merlin takes over");
        app.settle();
        check_frame(app, initial_size);
        check_merlin_transfers(app);
        require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
        expect_no_errors(app, "with Merlin after others");
    }

    choose(app, menu, own.GetString());
    expect(app.viewport.id() == own && std::get<bool>(renderer_setting(app, flag).first) != initial,
           "the first renderer has kept its settings");
    expect(still_image(app).pixels == before.pixels, "the first renderer draws as before, with the highlight");
    for (const auto& setting : app.workbench.renderer()->settings())
        if (setting.name == flag) require(app.workbench, workbench::SetRendererSettings{{{setting.key, initial}}});
    expect_no_errors(app, "after switching the renderer");
    require(app.workbench, workbench::SelectPrims{selection});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    check_frame(app, initial_size);
}

// A renderer that improves its image over many frames is paused and stopped, and has settings of every type. It is that
// of the tests, whose grey says how many of its 40 samples it took.
void check_background_renderer(const Options& options) {
    Application app(options);
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    app.window.poll(false);
    expect_validation(app);
    const auto samples = [&] {
        const auto image = app.viewport.read();
        for (int i = 0; i <= 40; ++i)
            if (close(Color{image->pixels[0], image->pixels[1], image->pixels[2]},
                      encode_srgb(i / 40., i / 40., i / 40.)))
                return i;
        throw std::runtime_error("Smoke test: the image is not one of the renderer's");
    };
    const auto named = [&](const char* text) {
        require(app.workbench, workbench::ShowHeadsUp{{.gpu = true}});
        app.show_report();
        const auto result = take(app.runtime->semantic("hud-renderer")).name;
        const auto figures = take(app.runtime->semantic("hud-figures")).name;
        std::cout << result << '\n' << figures << '\n';
        require(app.workbench, without_heads_up);
        app.settle();
        return result.starts_with(text) &&
               figures.find("Samples done: " + std::to_string(samples())) != std::string::npos;
    };
    expect(app.frame() && samples() == 1 && app.changed, "the image improves over many frames");
    expect(app.frame() && samples() == 2 && named("Hydra: Test Renderer\n"), "each frame has another sample");

    // While it is paused, the window rests with the image that it has.
    choose(app, "view-menus-renderer", "pause");
    app.settle();
    expect(app.frame() && !app.changed, "a paused renderer needs no more frames");
    const auto paused = samples();
    expect(app.frame() && samples() == paused && named("Hydra: Test Renderer (paused)\n"), "a paused image stays");
    press(app, 'P', {VK_CONTROL});
    expect(app.frame() && samples() == paused + 1 && app.changed, "it goes on from there");

    press(app, VK_OEM_5, {VK_CONTROL});
    expect(app.frame() && !app.changed, "a stopped renderer needs no more frames");
    const auto stopped = samples();
    expect(app.frame() && samples() == stopped && named("Hydra: Test Renderer (stopped)\n"), "a stopped image stays");
    choose(app, "view-menus-renderer", "stop");
    expect(app.frame() && samples() < stopped, "it starts again");
    // Another view starts it by itself.
    press(app, VK_OEM_5, {VK_CONTROL});
    expect(app.frame() && app.viewport.stopped(), "it stops again");
    require(app.workbench, workbench::ZoomCamera{0.5});
    expect(app.frame() && samples() == 1 && !app.viewport.stopped() && app.changed, "a moved camera starts it");
    for (int i = 0; i < 60 && app.changed; ++i) app.frame();
    expect(!app.changed && samples() == 40, "the image converges");

    // Every type of setting, from the dialog to the renderer.
    choose(app, "view-menus-renderer", "settings", "more");
    click(app, renderer_setting(app, "Flag").second);
    app.dispatch_input();
    type_setting(app, "Whole number", L"-12");
    type_setting(app, "Whole number from zero", L"7");
    type_setting(app, "Real number", L"0.7");
    type_setting(app, "Text", L"\x3042");
    click(app, "renderer-apply");
    app.dispatch_input();
    const auto has = [&](const char* name, const workbench::SettingValue& value) {
        return renderer_setting(app, name).first == value;
    };
    const auto all = [&] {
        return has("Flag", true) && has("Whole number", -12) && has("Whole number from zero", 7) &&
               has("Real number", 0.7f) && has("Text", std::string("\xe3\x81\x82"));
    };
    expect(all(), "the dialog sets every type of setting");
    type_setting(app, "Whole number from zero", L"-1");
    type_setting(app, "Real number", L"3");
    click(app, "renderer-apply");
    app.dispatch_input();
    expect(all() && !app.message->read().empty(), "one wrong value changes nothing");
    click(app, "renderer-cancel");
    app.dispatch_input();

    // Another stage gets a renderer that has the settings and runs.
    require(app.workbench, workbench::PauseRenderer{});
    require(app.workbench, workbench::ReopenStage{});
    app.settle();
    expect(app.frame() && all() && !app.viewport.paused() && samples() == 1, "the next stage is drawn anew");
    expect_no_errors(app, "with a renderer in the background");
    std::cout << "Smoke test passed\n";
}

} // namespace kumiusd::native
