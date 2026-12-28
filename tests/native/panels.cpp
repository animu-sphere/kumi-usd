#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <string>
#include <utility>
#include <ui/dispatch.hpp>

namespace kumiusd::native {

namespace authoring = kumihimo::authoring;
using ui::take;

// The window passes on what the prim tree needs: presses, keys, text and the wheel.
void check_prims(Application& app) {
    const auto window = app.window.handle();
    const auto selects = [&](const char* path) {
        return app.workbench.selection() == pxr::SdfPathVector{pxr::SdfPath(path)};
    };
    const auto key = [&](WPARAM code) {
        SendMessageW(window, WM_KEYDOWN, code, 1);
        app.dispatch_input();
    };
    click(app, "prims-item-/World");
    app.dispatch_input();
    expect(selects("/World"), "a click selects a prim");
    key(VK_RIGHT);
    key(VK_DOWN);
    key(VK_RETURN);
    expect(selects("/World/Ground"), "keys expand, move and select in the prim tree");

    click(app, "prim-search");
    for (const wchar_t unit : std::wstring(L"Sur\xd83d\xde00")) SendMessageW(window, WM_CHAR, unit, 1);
    app.dispatch_input();
    expect(app.workbench.prim_rows()->search == "Sur\xf0\x9f\x98\x80", "typed text reaches the search");
    key(VK_BACK);
    expect(app.workbench.prim_rows()->matches == 2, "the search finds prims");
    expect(app.frame(), "a search presents");
    key(VK_ESCAPE);
    expect(app.workbench.prim_rows()->search.empty(), "Escape ends the search");

    // Every row, in a window too low for them.
    for (const char* path : {"/World/Materials/Green/Surface", "/World/Materials/Orange/Surface"})
        require(app.workbench, workbench::SelectPrims{{pxr::SdfPath(path)}});
    app.settle();
    resize(app, {800, 300});
    expect(app.frame(), "a low window presents");
    const auto offset = [&] { return app.runtime->scroll("prims")->geometry.offset.y; };
    auto at = center(app, "prims");
    ClientToScreen(window, &at);
    const auto wheel = [&](int notches) {
        const auto before = offset();
        SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), MAKELPARAM(at.x, at.y));
        app.dispatch_input();
        return offset() - before;
    };
    wheel(20);
    expect(offset() == 0 && wheel(-1) > 0 && wheel(1) < 0, "the wheel scrolls the prim tree");
    require(app.workbench, workbench::SelectPrims{});
    app.settle();
    resize(app, initial_size);
    expect(app.frame(), "the window presents again");
}

// The window shows the selected prim's properties, and its values follow the time.
void check_properties(Application& app) {
    const auto value = [&](const char* property) {
        return take(app.runtime->semantic(authoring::table_cell_id("properties", property, "value")))
            .value.value_or("");
    };
    const auto time = app.workbench.time();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
    app.settle();
    expect(app.frame(), "properties present");
    const auto right = [&](const char* id) {
        const auto bounds = take(app.runtime->semantic(id)).visible_bounds(app.runtime->presentation().layout);
        return bounds.origin.x + bounds.size.width;
    };
    expect(app.request.content.origin.x - right("prims") < 40, "the tree fills the width beside the viewport");
    expect(value("doubleSided") == "false", "the window shows the selected prim's properties");
    const auto first_layer = [&] {
        return take(app.runtime->semantic(authoring::table_cell_id("layers", "0", "value"))).value.value_or("");
    };
    click(app, "inspector-tab-layers");
    app.dispatch_input();
    app.settle();
    expect(app.frame(), "the layers present");
    expect(first_layer().find("typeName: Mesh") != std::string::npos, "the window shows the selected prim's layers");
    click(app, "properties-item-accelerations");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && app.workbench.property() == "accelerations", "a click selects a property");
    click(app, "inspector-tab-metadata");
    app.dispatch_input();
    app.settle();
    take(app.runtime->update([](authoring::Change& change) { change.reveal_item("properties", "xformOp:translate"); }));
    for (const auto& [code, text] : {std::pair{0.0, "(-0.5, 0, 0)"}, {48.0, "(0.5, 0, 0)"}}) {
        require(app.workbench, workbench::SetTime{code});
        app.settle();
        expect(value("xformOp:translate") == text, "a value follows the time");
    }
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{true});
    require(app.workbench, workbench::SelectPrims{});
    app.settle();
}

// The button requests a command, and says what it does next.
void check_playing(Application& app) {
    expect(!app.runtime->focused(), "nothing has the focus at first");
    for (const bool playing : {false, true}) {
        press(app, VK_SPACE, {});
        expect(app.workbench.playing() == playing, "Space toggles playback without a focused control");
    }
    // The last two clicks arrive together, and cancel each other out.
    for (const auto& [clicks, playing] : {std::pair{1, false}, {1, true}, {2, true}}) {
        for (int i = 0; i < clicks; ++i) click(app, "play");
        app.dispatch_input();
        expect(app.workbench.playing() == playing &&
                   take(app.runtime->semantic("play")).name == (playing ? "Stop" : "Play"),
               "the button toggles playback");
    }
    for (const bool playing : {false, true}) {
        press(app, VK_SPACE, {}); // The button has the focus, and takes it once.
        expect(app.workbench.playing() == playing, "Space toggles playback");
    }
}

// The slider, the frame field and the arrow keys reach the time, and the scene on the screen follows it.
void check_timeline(Application& app) {
    const auto window = app.window.handle();
    const auto presents = [&](double time) {
        app.settle();
        expect(app.workbench.time() == time, "the timeline sets the time");
        expect(take(app.runtime->semantic("frame")).value == authoring::format_number(time), "the field shows it");
        check_frame(app, initial_size);
    };
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    click(app, "frames");
    app.dispatch_input();
    presents(24);
    const auto [x, y] = center(app, "frames");
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(1279, y));
    SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(1279, y));
    app.dispatch_input();
    presents(48);
    click(app, "frame");
    app.dispatch_input();
    press(app, 'A', {VK_CONTROL});
    for (const wchar_t unit : std::wstring(L"36")) SendMessageW(window, WM_CHAR, unit, 1);
    press(app, VK_RETURN, {});
    presents(36);
    click(app, "play");
    click(app, "play"); // Which has the focus now, and leaves the arrows to the frames.
    app.dispatch_input();
    press(app, VK_LEFT, {});
    presents(35);
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
}

} // namespace kumiusd::native
