#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <iostream>
#include <string>
#include <string_view>
#include <ui/dispatch.hpp>

namespace kumiusd::native {

namespace authoring = kumihimo::authoring;
using ui::take;

// The heads-up display is in the corners of the view, says what was measured, and costs ordinary frames no readback.
void check_heads_up(Application& app, bool merlin) {
    const auto shows = [&](const char* id, const std::string& text) {
        const auto node = app.runtime->semantic(id);
        return node && node.value->name.find(text) != std::string::npos;
    };
    const auto playing = app.workbench.playing();
    const auto time = app.workbench.time();
    require(app.workbench, workbench::ShowHeadsUp{{.gpu = true, .subtree = true}});
    app.settle();
    expect(app.frame(), "the heads-up display presents");
    app.report.clear();
    const auto before = app.presenter.counters();
    const auto copies = app.viewport.copies().count;
    for (int i = 0; i < 60; ++i) {
        app.workbench.advance(1.0 / 60);
        app.window.poll(false); // Without settling, which would also update the timeline's texts.
        expect(app.frame(), "a frame below the heads-up display presents");
        expect(app.presenter.completed()->cpu_idle_wait == 0, "the heads-up display does not wait for the device");
    }
    const auto& after = app.presenter.counters();
    expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks &&
               app.viewport.copies().count == copies + 60,
           "the heads-up display reads nothing back");
    expect(after.glyph_uploads <= before.glyph_uploads + win32::Presenter::frames_in_flight,
           "an unchanged heads-up display uploads no glyphs");
    app.show_report();
    win32::Capture capture;
    expect(app.frame(&capture), "measured figures present");
    for (const char* id : {"hud-renderer", "hud-view", "hud-figures", "hud-subtree"})
        std::cout << take(app.runtime->semantic(id)).name << '\n';
    const auto& extent = app.request.extent;
    expect(shows("hud-renderer", merlin ? "Merlin" : "Hydra: Storm") && shows("hud-renderer", "Hgi: Vulkan") &&
               shows("hud-renderer", std::to_string(extent.width) + " x " + std::to_string(extent.height)),
           "the renderer, its Hgi and the size are named");
    expect(shows("hud-view", "Camera: Camera\nComplexity: Low"), "the camera and complexity are named");
    expect(shows("hud-figures", "Playback: ") && shows("hud-figures", " FPS)") &&
               !shows("hud-figures", "Render (CPU): not") && !shows("hud-figures", "GPU scene span: not"),
           "the frames are measured");
    expect(shows("hud-figures", "GPU renderer: not measured") != merlin &&
               shows("hud-figures", "GPU memory: not reported") == merlin &&
               shows("hud-figures", "textures: ") != merlin,
           "what the renderer reports is shown, and what it does not is said");
    expect(shows("hud-subtree", "Mesh: ") && shows("hud-subtree", "Faces: "), "the whole stage is counted");

    // Each is in its corner of the view.
    const auto& view = app.request.content;
    const auto box = [&](const char* id) {
        return take(app.runtime->semantic(id)).visible_bounds(app.runtime->presentation().layout);
    };
    const auto near_edges = [&](const char* id, bool right, bool bottom) {
        const auto [origin, size] = box(id);
        const auto x = right ? view.origin.x + view.size.width - origin.x - size.width : origin.x - view.origin.x;
        const auto y = bottom ? view.origin.y + view.size.height - origin.y - size.height : origin.y - view.origin.y;
        return x >= 0 && x < 12 && y >= 0 && y < 12;
    };
    expect(near_edges("hud-subtree", false, false) && near_edges("hud-renderer", true, false) &&
               near_edges("hud-figures", false, true) && near_edges("hud-view", true, true),
           "the heads-up display is in the corners");
    const auto [origin, size] = box("hud-view");
    const auto u = (origin.x + 3 - view.origin.x) / view.size.width,
               v = (origin.y + 3 - view.origin.y) / view.size.height;
    expect(!close(viewport_pixel(app, capture, u, v),
                  fixture_color((2 * u - 1) * extent.width / extent.height, 1 - 2 * v, app.workbench.time())),
           "the heads-up display is drawn over the scene");

    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    expect(shows("hud-figures", "Playback: stopped"), "a still stage has no playback rate");
    press(app, 'D', {VK_CONTROL});
    app.settle();
    expect(app.frame() && !app.runtime->semantic("hud-renderer") && !app.runtime->semantic("hud-figures"),
           "Ctrl+D hides the heads-up display");
    press(app, 'D', {VK_CONTROL});
    app.settle();
    expect(app.frame() && shows("hud-figures", "Playback"), "Ctrl+D shows it again");
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    app.show_time(); // Also while the stage plays, when it waits otherwise. The Play button toggles what it shows.
}

// The keyboard opens a menu, moves in it and closes it.
void check_menus(Application& app) {
    press(app, VK_F10, {});
    press(app, VK_DOWN, {});
    expect(app.open_menu->read() == "file", "F10 and the down arrow open the first menu");
    expect(bool(app.runtime->presentation().tree.find("menus-file-menu-shortcut-open")), "a menu shows shortcuts");
    press(app, VK_DOWN, {});
    expect(app.runtime->focused() == "menus-file-menu-item-reopen", "the arrows move in a menu");
    press(app, VK_ESCAPE, {});
    expect(app.open_menu->read().empty(), "Escape closes a menu");
    press(app, VK_ESCAPE, {});
    click(app, "menus-file");
    app.dispatch_input();
    // A press outside a menu's own bar only closes it, also on the other bar.
    for (const char* open : {"", "camera"}) {
        click(app, "view-menus-camera");
        app.dispatch_input();
        expect(app.open_menu->read().empty() && app.view_menu->open_menu() == open, "one menu is open at a time");
    }
    const auto camera = app.workbench.scene_camera();
    click_scene(app, 0.9, 0.5); // Beside the menu.
    expect(app.view_menu->open_menu().empty() && app.workbench.scene_camera() == camera, "a press closes a menu");

    // The menu over the prim tree checks the kinds of prims that it shows.
    for (const bool shown : {true, false}) {
        click(app, "prim-menus-show");
        app.dispatch_input();
        const auto item = take(app.runtime->semantic("prim-menus-show-menu-item-undefined"));
        expect(item.role == kumihimo::SemanticRole::menu_item_checkbox && item.selected == !shown,
               "the Show menu says what is shown");
        press(app, VK_ESCAPE, {});
        app.dispatch_input();
        choose(app, "prim-menus-show", "undefined");
        app.settle();
        expect(app.workbench.prim_kinds().undefined == shown && app.open_prim_menu->read().empty() &&
                   app.kinds_shown[2]->read() == shown,
               "the Show menu shows and hides kinds of prims");
        expect(app.frame(), "the prim tree presents");
    }

    for (const bool used : {false, true}) {
        choose(app, "prim-menus-show", "display_names");
        app.settle();
        expect(app.workbench.uses_display_names() == used && app.display_names_used->read() == used &&
                   app.open_prim_menu->read().empty(),
               "the Show menu says whether display names are used");
    }

    // It also expands the prim tree to a level, and so do Alt and a digit.
    const auto rows = [&] {
        app.settle();
        expect(app.message->read().empty(), "the prim tree expands");
        return app.workbench.prim_rows()->rows.size();
    };
    choose(app, "prim-menus-show", "depth", "none");
    expect(rows() == 1 && app.open_prim_menu->read().empty() && app.open_prim_submenus->read().empty(),
           "Collapse All leaves the root alone and closes the menu");
    choose(app, "prim-menus-show", "depth", "1");
    const auto level = rows();
    choose(app, "prim-menus-show", "depth", "all");
    const auto all = rows();
    expect(level > 1 && all > level, "Level 1 shows the root's children, and Expand All shows more");
    press(app, '0', {VK_MENU});
    expect(rows() == 1, "Alt+0 collapses all");
    press(app, '1', {VK_MENU});
    expect(rows() == level, "Alt+1 expands to the first level");
    press(app, '9', {VK_MENU});
    expect(rows() == all, "Alt+9 expands all");
    press(app, '1', {});
    expect(rows() == all, "a digit alone does nothing");
    expect(app.frame(), "the expanded prim tree presents");
}

// The scene debugger looks into the scene that the renderer draws, and follows it.
void check_hydra_scene(Application& app) {
    const auto shown = [&](const std::string& id) { return bool(app.runtime->semantic(id)); };
    const auto operate = [&](const std::string& id) {
        take(app.runtime->update([&](authoring::Change& change) {
            const std::string_view control = id;
            for (const std::string table : {"scene-prims", "scene-sources"})
                for (const std::string part : {"-item-", "-toggle-"})
                    if (control.starts_with(table + part))
                        change.reveal_item(table, std::string(control.substr((table + part).size())));
        }));
        click(app, id);
        app.dispatch_input();
        app.settle();
        expect(app.frame(), "the scene debugger presents");
    };
    const auto summary = [&] { return take(app.runtime->semantic("scene-summary")).name; };
    choose(app, "menus-window", "scene");
    app.settle();
    expect(app.frame() && app.scene->open().read() && !shown("properties"), "the Window menu opens the scene debugger");
    expect(!take(app.runtime->semantic("scene-index")).value.value_or("").empty(), "the renderer's scene has a name");
    operate("scene-prims-toggle-/World");
    operate("scene-prims-item-/World/Object");
    operate("scene-sources-toggle-xform");
    operate("scene-sources-item-xform/matrix");
    expect(summary().starts_with("matrix: "), "the scene debugger shows a value");
    // It follows the time, by itself.
    const auto playing = app.workbench.playing();
    const auto time = app.workbench.time();
    const auto matrix = [&](double code) {
        require(app.workbench, workbench::SetPlaying{false});
        require(app.workbench, workbench::SetTime{code});
        app.settle();
        app.frame();
        app.show_scene(); // As the loop does after a frame.
        expect(!app.scene->show(true), "the scene debugger rests in a still scene");
        std::string text;
        for (int row = 0; shown(authoring::table_cell_id("scene-value", std::to_string(row), "value")); ++row)
            text += take(app.runtime->semantic(authoring::table_cell_id("scene-value", std::to_string(row), "value")))
                        .value.value_or("");
        return text;
    };
    const auto first = matrix(0), second = matrix(48);
    std::cout << "Hydra's matrix: " << first << " and " << second << '\n';
    expect(!first.empty() && !second.empty() && first != second, "the scene debugger follows the time");
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    choose(app, "menus-window", "scene");
    app.settle();
    expect(app.frame() && !app.scene->open().read() && shown("properties"),
           "the Window menu closes the scene debugger");

    choose(app, "menus-window", "flags");
    app.settle();
    expect(app.frame() && app.debug_flags->is_open() && shown("debug-flags"), "the Window menu opens the debug flags");
    click(app, "debug-flags-close");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && !app.debug_flags->is_open(), "the debug flags close");
}

// What a person does with a stage that they do not know yet: open it, search for a prim, select it, read its properties
// and look at it. Only input to the window, so every part of the application takes part.
// The window leaves out the panels, and brings them back as they were.
void check_viewer_mode(Application& app) {
    const auto shown = [&](const char* id) { return bool(app.runtime->semantic(id)); };
    const auto presents = [&] {
        app.dispatch_input();
        app.settle();
        expect(app.frame(), "the viewer-only mode presents");
    };
    const auto selection = app.workbench.selection();
    const auto playing = app.workbench.playing();
    require(app.workbench, workbench::SetPlaying{false});
    presents();
    const auto before = app.request.content;
    choose(app, "menus-window", "viewer");
    presents();
    const auto alone = app.request.content;
    expect(app.viewer_only->read() && !shown("prim-search") && !shown("properties") && !shown("inspector") &&
               !shown("status-path"),
           "the Window menu hides the panels");
    expect(shown("play") && shown("menus-file") && shown("view-menus-camera"), "the menus and the timeline stay");
    expect(alone.origin.x == 0 && alone.size.width * app.window.scale() == app.presenter.extent().width &&
               alone.size.height > before.size.height + 100,
           "the scene takes the place of the panels");
    // What needs the panels waits for them, and everything else works.
    require(app.workbench, workbench::SelectPrims{});
    presents();
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
    presents();
    press(app, 'F', {});
    presents();
    const auto framed = view_of(app.workbench);
    press(app, 'J', {});
    presents();
    expect(view_of(app.workbench) != framed, "J returns to the view before the framing");
    press(app, 'J', {});
    presents();
    expect(view_of(app.workbench) == framed, "J a second time returns to the framed view");
    press(app, 'J', {});
    presents();
    press(app, VK_F11, {});
    presents();
    const auto after = app.request.content;
    expect(!app.viewer_only->read() && after.origin.x == before.origin.x && after.origin.y == before.origin.y &&
               after.size.width == before.size.width && after.size.height == before.size.height,
           "F11 brings the panels back in their sizes");
    expect(shown("prims-item-/World/Object") && shown("properties") && shown("status-path"),
           "the panels show what was selected without them");
    // The scene debugger is one of the panels, so opening it brings them back.
    press(app, VK_F11, {});
    presents();
    choose(app, "menus-window", "scene");
    presents();
    expect(!app.viewer_only->read() && shown("scene-prims"), "the scene debugger opens with the panels");
    choose(app, "menus-window", "scene");
    presents();
    expect(app.message->read().empty(), "nothing went wrong without the panels");
    require(app.workbench, workbench::SelectPrims{selection});
    require(app.workbench, workbench::ExpandPrim{pxr::SdfPath("/World"), false}); // The selection expanded it.
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    expect_no_errors(app, "with the scene alone");
}

} // namespace kumiusd::native
