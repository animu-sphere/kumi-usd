#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <files.hpp>
#include <ui/dispatch.hpp>
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>

namespace kumiusd::native {

namespace authoring = kumihimo::authoring;
using ui::take;

// A change on the stage reaches the screen: the ground goes away.
void check_stage_change(Application& app) {
    const auto stage = app.workbench.stage();
    const auto ground = stage->GetPrimAtPath(pxr::SdfPath("/World/Ground"));
    stage->SetEditTarget(stage->GetSessionLayer());
    const auto revision = app.workbench.revision();
    ground.SetActive(false);
    app.changed = false;
    app.settle();
    expect(app.changed && app.workbench.revision() == revision + 1, "a change on the stage asks for a frame");
    win32::Capture capture;
    expect(app.frame(&capture), "a changed stage presents");
    expect(!close(viewport_pixel(app, capture, 0.5, 0.9), fixture_color(0, -0.8, 0)), "the change is shown");
    ground.SetActive(true);
    app.settle();
}

// The File menu opens another stage and reads it again from disk, with a new renderer, while frames are in flight.
void check_opening(Application& app, const Options& options) {
    // The fixture without its ground, and then with it.
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-\u3042-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto path = directory / "other.usda";
    const auto whole = read_file(path_of(options.stage));
    auto part = whole;
    const std::string ground = "def Mesh \"Ground\"";
    part.replace(part.find(ground), ground.size(), "def Scope \"Ground\"");
    const auto write = [&](const std::string& text) { std::ofstream(path, std::ios::binary) << text; };
    write(part);

    const auto presents = [&] {
        app.settle();
        expect(app.frame(), "a frame presents after a menu's command");
    };
    const auto open = [&] {
        choose(app, "menus-file", "open");
        presents();
    };
    const auto reopen = [&] {
        choose(app, "menus-file", "reopen");
        presents();
    };
    const auto original = app.workbench.stage();
    const auto choose = std::exchange(app.choose_stage, [] { return std::nullopt; });
    open();
    expect(app.workbench.stage() == original && app.message->read().empty(), "a cancelled dialog changes nothing");
    app.choose_stage = [&] { return directory / "missing.usda"; };
    press(app, 'O', {VK_CONTROL});
    presents();
    expect(app.workbench.stage() == original && app.message->read().find("missing.usda") != std::string::npos,
           "a failure is shown and keeps the stage");
    app.choose_stage = [&] { return path; };
    open();
    expect(app.workbench.stage() != original && app.rendered == app.workbench.stage() && app.message->read().empty(),
           "the chosen stage opens");
    expect(GetWindowTextLengthW(app.window.handle()) == int(std::wstring(L"other.usda - KumiUSD").size()),
           "the title names the stage");
    win32::Capture capture;
    require(app.workbench,
            workbench::OpenStage{app.workbench.stage()->GetRootLayer()->GetIdentifier(), pxr::SdfPath("/Camera")});
    expect(app.frame(&capture), "the other stage presents");
    expect(close(viewport_pixel(app, capture, 0.5, 0.9), encode_srgb(1, 0.3, 0.02)),
           "without its ground, the stage shows what lies behind");

    write(whole);
    // OpenUSD compares modification times in whole seconds on Windows.
    std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) + std::chrono::seconds(2));
    reopen();
    expect(app.message->read().empty() && app.workbench.scene_camera() == pxr::SdfPath("/Camera"),
           "reopening keeps the camera");
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
    press(app, 'R', {VK_CONTROL, VK_SHIFT});
    presents();
    expect(!app.message->read().empty(), "a stage that is gone cannot be reopened");
    check_frame(app, initial_size);

    app.choose_stage = choose;
    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
}

// The Edit menu loads and unloads the selected prim, and the File menu reads the layers again, in the same renderer.
void check_loading(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-loading-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    // The fixture's scene as a payload, first without its ground and then with it.
    const auto whole = read_file(path_of(options.stage));
    auto part = whole;
    const std::string ground = "def Mesh \"Ground\"";
    part.replace(part.find(ground), ground.size(), "def Scope \"Ground\"");
    const auto world = directory / "world.usda", root = directory / "root.usda";
    const auto write = [](const std::filesystem::path& path, const std::string& text) {
        std::ofstream(path, std::ios::binary) << text;
    };
    write(world, part);
    write(root, "#usda 1.0\ndef \"Camera\" (references = @./world.usda@</Camera>) {}\n"
                "def \"World\" (kind = \"component\"; payload = @./world.usda@</World>) {}\n");
    const auto name = root.u8string();
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    const auto shows = [&](const Color& color) {
        app.dispatch_input();
        app.settle();
        win32::Capture capture;
        expect(app.frame(&capture), "a frame presents while loading");
        return close(viewport_pixel(app, capture, 0.5, 0.9), color, 3); // A highlight is rounded.
    };
    expect(shows(encode_srgb(1, 0.3, 0.02)), "without its ground, the payload shows what lies behind");
    expect(!app.loadable->read(), "without a selection, there is nothing to load");
    click(app, "menus-edit");
    app.dispatch_input();
    expect(app.frame(), "the Edit menu presents");
    click(app, "menus-edit-menu-item-unload");
    app.dispatch_input();
    expect(app.workbench.stage()->GetPrimAtPath(pxr::SdfPath("/World")).IsLoaded(), "a disabled item does nothing");
    press(app, VK_ESCAPE, {});
    expect(app.open_menu->read().empty(), "Escape closes the Edit menu");

    click(app, "prims-item-/World");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && app.loadable->read(), "a prim with a payload can be unloaded");
    const auto stage = app.workbench.stage();
    choose(app, "menus-edit", "unload");
    expect(shows(fixture_color(0, 0.9, 0)), "an unloaded payload disappears");
    choose(app, "menus-edit", "load");
    expect(shows(highlighted_color(app, 1, 0.3, 0.02)), "a loaded payload appears, still selected");

    expect(!app.visibility_set->read(), "there is no visibility to remove from the session");
    click(app, authoring::table_cell_id("prims", "/World", "vis"));
    expect(shows(fixture_color(0, 0.9, 0)) && app.visibility_set->read(), "a click in the prim tree hides a prim");
    choose(app, "menus-edit", "remove_visibility");
    expect(shows(highlighted_color(app, 1, 0.3, 0.02)) && !app.visibility_set->read(),
           "the Edit menu removes the session's visibility");

    // By the menu and its keys. The ground is not in the payload yet, so the orange prim behind it shows.
    const auto orange = [&] { return shows(highlighted_color(app, 1, 0.3, 0.02)); };
    const auto nothing = [&] { return shows(fixture_color(0, 0.9, 0)); };
    choose(app, "menus-edit", "make_invisible");
    expect(nothing(), "Make Invisible hides the selected prim");
    choose(app, "menus-edit", "make_visible");
    expect(orange(), "Make Visible shows it again");
    press(app, 'H', {VK_CONTROL});
    expect(nothing(), "Ctrl+H hides the selected prim");
    press(app, 'H', {VK_SHIFT});
    expect(orange(), "Shift+H shows it again");
    press(app, 'H', {VK_CONTROL});
    expect(nothing(), "Ctrl+H hides it once more");
    press(app, 'U', {VK_CONTROL});
    expect(orange() && !app.visibility_set->read(), "Ctrl+U removes the session's visibility");
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
    app.settle();
    press(app, 'H', {VK_MENU});
    expect(nothing(), "Alt+H hides all but the selected prim");
    app.requested.push_back(workbench::SelectPrims{});
    app.execute_requested();
    press(app, 'H', {VK_CONTROL});
    press(app, 'H', {VK_MENU});
    press(app, 'H', {VK_SHIFT});
    press(app, 'U', {VK_CONTROL});
    expect(nothing() && app.message->read().empty(), "without a selection, these keys do nothing");
    press(app, 'U', {VK_SHIFT});
    expect(shows(encode_srgb(1, 0.3, 0.02)), "Shift+U resets all visibility");

    const auto select_world = [&] {
        click(app, "prims-item-/World");
        app.dispatch_input();
        app.settle();
        expect(app.frame(), "a selected prim presents");
    };
    select_world();
    expect(app.can_deactivate->read() && !app.can_activate->read(), "an active prim can only be deactivated");
    choose(app, "menus-edit", "deactivate");
    expect(nothing() && app.workbench.selection().empty(), "a deactivated prim disappears and is deselected");
    select_world();
    expect(app.can_activate->read() && !app.can_deactivate->read(), "an inactive prim can only be activated");
    choose(app, "menus-edit", "activate");
    expect(orange() && app.message->read().empty(), "an activated prim appears, still selected");

    const auto choose_mode = [&](const char* mode) {
        click(app, authoring::table_cell_id("prims", "/World", "draw_mode"));
        app.dispatch_input();
        expect(app.frame(), "the menu with the draw modes presents");
        click(app, std::string("draw-modes-item-") + mode);
        return orange();
    };
    expect(!choose_mode("origin"), "the axes at its origin take the place of the model");
    expect(choose_mode("default"), "the default mode shows the model itself");
    expect(!choose_mode("bounds"), "its bounds take the place of the model");
    expect(choose_mode("clear") && app.message->read().empty(), "without the session's mode, the model is back");
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World")}});
    app.settle();

    write(world, whole);
    // OpenUSD compares modification times in whole seconds on Windows.
    std::filesystem::last_write_time(world, std::filesystem::last_write_time(world) + std::chrono::seconds(2));
    press(app, 'R', {VK_CONTROL});
    expect(shows(highlighted_color(app, 0.05, 0.4, 0.1)), "reloading shows what is on disk");
    require(app.workbench, workbench::SelectPrims{});
    choose(app, "menus-file", "reload");
    app.settle();
    expect(app.workbench.stage() == stage && app.rendered == stage && app.message->read().empty(),
           "reloading keeps the stage");
    check_frame(app, initial_size);

    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

// The properties let a person switch a variant, here one that hides the ground.
void check_variants(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-variants-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    std::filesystem::copy_file(path_of(options.stage), directory / "world.usda");
    const auto root = directory / "root.usda";
    std::ofstream(root, std::ios::binary) << R"(#usda 1.0
def "Camera" (references = @./world.usda@</Camera>) {}
def "World" (
    references = @./world.usda@</World>
    variants = {
        string ground = "shown"
    }
    prepend variantSets = "ground"
) {
    variantSet "ground" = {
        "hidden" {
            over "Ground" (active = false) {}
        }
        "shown" {}
    }
}
)";
    const auto name = root.u8string();
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    const auto choose = [&](const char* option) {
        const std::string box = "variant-/World-ground";
        for (const auto& id : {box, box + "-option-" + option}) {
            click(app, id);
            app.dispatch_input();
            app.settle();
            expect(app.frame(), "a list of variants presents");
        }
    };
    const auto shows = [&](const Color& color) {
        win32::Capture capture;
        expect(app.frame(&capture), "a frame presents after a variant is chosen");
        return close(viewport_pixel(app, capture, 0.5, 0.9), color, 3);
    };
    app.settle();
    expect(app.frame(), "the stage with variants presents");
    click(app, "prims-item-/World");
    app.dispatch_input();
    app.settle();
    expect(shows(highlighted_color(app, 0.05, 0.4, 0.1)), "the ground is shown at first");
    choose("hidden");
    expect(shows(highlighted_color(app, 1, 0.3, 0.02)), "without its ground, the stage shows what lies behind");
    choose("(reset)");
    expect(shows(highlighted_color(app, 0.05, 0.4, 0.1)) && app.message->read().empty(),
           "a reset shows what the files say");

    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

void check_workflow(Application& app, const Options& options) {
    const auto window = app.window.handle();
    const auto original = std::exchange(app.choose_stage, [&] { return path_of(options.stage); });
    const auto presents = [&](win32::Capture* capture = nullptr) {
        app.dispatch_input();
        app.settle();
        expect(app.frame(capture), "a step of the workflow presents");
    };
    const auto shows = [&](const Color& color) {
        win32::Capture capture;
        presents(&capture);
        return close(viewport_pixel(app, capture, 0.5, 0.5), color);
    };
    const auto ground = fixture_color(0, -1, 0);

    const auto stage = app.workbench.stage();
    choose(app, "menus-file", "open");
    presents();
    expect(app.workbench.stage() != stage && app.workbench.selection().empty() && !app.workbench.playing(),
           "the menu opens the stage anew");
    expect(shows(ground), "the whole stage is in view, with its ground in the middle");

    click(app, "prim-search");
    for (const wchar_t unit : std::wstring(L"object")) SendMessageW(window, WM_CHAR, unit, 1);
    presents();
    expect(app.workbench.prim_rows()->matches == 1, "the search finds the prim");
    click(app, "prims-item-/World/Object");
    presents();
    expect(app.workbench.selection() == pxr::SdfPathVector{pxr::SdfPath("/World/Object")}, "a click selects the match");
    expect(take(app.runtime->semantic("property-summary")).name == "/World/Object" &&
               take(app.runtime->semantic(authoring::table_cell_id("properties", "doubleSided", "value"))).value ==
                   "false",
           "the properties are those of the selected prim");

    press(app, 'F', {});
    {
        win32::Capture capture;
        presents(&capture);
        expect(app.renderer == hydra::storm() ||
                   close(viewport_pixel(app, capture, 0.5, 0.5), encode_srgb(1, 0.3, 0.02)) && app.changed,
               "a moving camera does without the highlight that is slow");
        presents(&capture);
        expect(close(viewport_pixel(app, capture, 0.5, 0.5), highlighted_color(app, 1, 0.3, 0.02), 3),
               "F brings the selected prim to the middle, highlighted");
    }
    click(app, "prim-search");
    press(app, VK_ESCAPE, {});
    presents();
    expect(app.workbench.prim_rows()->search.empty() && app.runtime->semantic("prims-item-/World/Object"),
           "without the search, the tree still shows the selected prim");
    choose(app, "view-menus-camera", "reset");
    expect(shows(ground) && app.workbench.selection().size() == 1, "a reset shows the whole stage again");
    expect(app.message->read().empty(), "nothing went wrong");

    app.choose_stage = original;
    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
}

} // namespace kumiusd::native
