#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <array>
#include <ui/dispatch.hpp>

namespace kumiusd::native {

using ui::take;

// The window passes on the other buttons, Alt and the wheel, and the camera's view reaches the screen.
void check_camera(Application& app) {
    const auto window = app.window.handle();
    const auto from = center(app, "viewport");
    const auto send = [&](UINT message, WPARAM held, LONG right, LONG down) {
        SendMessageW(window, message, held, MAKELPARAM(from.x + right, from.y + down));
    };
    const auto alt = [](bool down) {
        std::array<BYTE, 256> keys{};
        GetKeyboardState(keys.data());
        keys[VK_MENU] = down ? 0x80 : 0;
        SetKeyboardState(keys.data());
    };
    const pxr::SdfPath prim("/Camera");
    expect(app.workbench.scene_camera() == prim, "the stage opens with the camera of the command line");
    alt(true);
    send(WM_MBUTTONDOWN, MK_MBUTTON, 0, 0);
    expect(GetCapture() == window, "a drag captures the mouse");
    send(WM_MOUSEMOVE, MK_MBUTTON, 40, 10);
    send(WM_MBUTTONUP, 0, 60, -20);
    alt(false);
    expect(GetCapture() != window, "the end of a drag releases the mouse");
    app.dispatch_input();
    expect(app.workbench.scene_camera().IsEmpty(), "a drag takes over from the scene's camera");
    // The fixture's camera shows two units from bottom to top, and the scene follows the pointer.
    const auto unit = 2 / double(app.request.extent.height);
    check_frame(app, initial_size, {-60 * unit, -20 * unit});

    const auto height = app.workbench.view_height(1);
    require(app.workbench, workbench::ShowHeadsUp{});
    app.settle();
    auto at = center(app, "hud-renderer"); // Which leaves its input to the scene.
    ClientToScreen(window, &at);
    SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(at.x, at.y));
    app.dispatch_input();
    require(app.workbench, without_heads_up);
    app.settle();
    expect(app.workbench.view_height(1) < height, "the wheel zooms in");
    alt(true);
    send(WM_RBUTTONDOWN, MK_RBUTTON, 0, 0);
    send(WM_MOUSEMOVE, MK_RBUTTON, -200, 0);
    ReleaseCapture(); // As when another window takes the mouse.
    send(WM_MOUSEMOVE, 0, 300, 0);
    alt(false);
    app.dispatch_input();
    expect(app.workbench.view_height(1) > height, "a drag zooms out, until the mouse is lost");
    choose(app, "view-menus-camera", "reset");
    expect(app.workbench.scene_camera() == prim, "a menu resets the view");
    check_frame(app, initial_size);
    choose(app, "view-menus-camera", "frame");
    expect(app.workbench.scene_camera().IsEmpty() && app.workbench.view_height(1) > 6, "a menu frames the stage");
    require(app.workbench, workbench::ResetCamera{});
}

// The free camera frames the fixture: its large ground is in the middle, and nothing is at the upper corners.
void check_free_camera(Options options) {
    options.camera = {};
    Application app(options);
    require(app.workbench, without_heads_up);
    app.settle();
    app.window.poll(false);
    win32::Capture capture;
    expect(app.frame(&capture), "the free camera's view presents");
    expect(close(viewport_pixel(app, capture, 0.5, 0.5), fixture_color(0, -1, 0)), "the free camera sees the stage");
    expect(close(viewport_pixel(app, capture, 0.97, 0.03), fixture_color(0, 0.9, 0)), "the stage fits the view");

    // The panel for the camera lies over the view, whose middle still takes the wheel.
    choose(app, "view-menus-camera", "adjust");
    app.settle();
    expect(app.frame(&capture) && bool(app.runtime->semantic("camera-near")), "the Camera menu opens the panel");
    const auto text = [&](const char* field) { return take(app.runtime->semantic(field)).value.value_or(""); };
    const auto near_text = text("camera-near");
    expect(text("camera-fov") == "60" && !near_text.empty(), "the panel shows the camera");
    auto at = center(app, "viewport");
    ClientToScreen(app.window.handle(), &at);
    SendMessageW(app.window.handle(), WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(at.x, at.y));
    app.dispatch_input();
    app.settle();
    expect(text("camera-near") != near_text, "the panel follows the camera");
    choose(app, "view-menus-camera", "reset");
    // The renderer clips what lies behind the far plane.
    click(app, "camera-far-given");
    app.dispatch_input();
    app.settle();
    expect(app.workbench.display().clipping.far_plane.has_value(), "the panel gives the far plane");
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.5), fixture_color(0, -1, 0)),
           "a plane that is given where it was changes nothing");
    require(app.workbench, workbench::SetClipping{{.far_plane = 0.5}});
    app.settle();
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.5), fixture_color(0, 0.9, 0)),
           "nothing is drawn behind the far plane");
    require(app.workbench, workbench::SetClipping{});
    app.settle();
    // The ground ends above the middle, and further up through a narrower lens.
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.35), fixture_color(0, 0.9, 0)),
           "the ground ends below here");
    require(app.workbench, workbench::SetFieldOfView{32});
    app.settle();
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.35), fixture_color(0, -1, 0)),
           "the renderer takes the field of view");
    require(app.workbench, workbench::SetFieldOfView{});

    // Locked, the ratio shows by a mask beside the camera's part of the view, with what else is chosen on its edge.
    require(app.workbench, workbench::LockAspect{0.5});
    app.settle();
    expect(app.frame(&capture), "the view with a mask presents");
    const auto view = app.request.content.size;
    const double edge = 0.5 - 0.25 * view.height / view.width, pixel = 1 / (view.width * app.window.scale());
    const Color mask{26, 26, 26};
    expect(close(viewport_pixel(app, capture, 0.97, 0.03), mask) &&
               close(viewport_pixel(app, capture, edge - 3 * pixel, 0.9), mask) &&
               close(viewport_pixel(app, capture, edge + 3 * pixel, 0.9), fixture_color(0, 0.9, 0)),
           "the mask ends where the camera's part of the view begins");
    require(app.workbench, workbench::ShowCameraGuides{{workbench::CameraMask::partial, true, true, false}});
    app.settle();
    expect(app.frame(&capture), "the view with a partial mask presents");
    const auto dimmed = viewport_pixel(app, capture, 0.97, 0.9), clear = viewport_pixel(app, capture, 0.5, 0.9);
    expect(dimmed != clear && !close(dimmed, mask), "the stage shows through a partial mask");
    const auto reticle = viewport_pixel(app, capture, 1 - edge - 5 / view.width, 0.5);
    expect(reticle[2] > 150 && reticle[0] < 60, "the reticles lie inside of the edge");
    require(app.workbench, workbench::ShowCameraGuides{});
    require(app.workbench, workbench::LockAspect{});
    click(app, "camera-panel-close");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && !app.camera_panel->open().read(), "the panel closes");
    expect_no_errors(app, "with the free camera");
}

} // namespace kumiusd::native
