#include <ui/camera_input.hpp>
#include <ui/dispatch.hpp>
#include <kumihimo/input/pointer.hpp>
#include <algorithm>
#include <cmath>

namespace kumiusd::ui {

using namespace kumihimo;

void CameraInput::handle(const InputEvent& event, const authoring::RuntimeUpdate& update,
                         const workbench::Workbench& workbench) {
    if (!workbench.stage()) return;
    if (const auto* press = std::get_if<PointerDown>(&event.data)) {
        if (drag_ || update.consumed || !press->modifiers.alt || !hits_scene(press->position)) return;
        auto motion = press->modifiers.control ? Motion::pan : Motion::orbit;
        if (press->button == PointerButton::middle) motion = Motion::pan;
        if (press->button == PointerButton::secondary) motion = Motion::zoom;
        drag_ = Drag{motion, press->pointer, press->button, press->position};
    } else if (const auto* motion = std::get_if<PointerMove>(&event.data)) {
        if (drag_ && drag_->pointer == motion->pointer) move(motion->position, workbench);
    } else if (const auto* release = std::get_if<PointerUp>(&event.data)) {
        if (!drag_ || drag_->pointer != release->pointer || drag_->button != release->button) return;
        move(release->position, workbench);
        drag_.reset();
    } else if (const auto* cancel = std::get_if<PointerCancel>(&event.data)) {
        if (drag_ && drag_->pointer == cancel->pointer) drag_.reset();
    } else if (const auto* wheel = std::get_if<Scroll>(&event.data)) {
        // One notch of 48 units scales by 0.88, as in usdview.
        if (!update.consumed && wheel->delta.y != 0 && hits_scene(wheel->position))
            submit_(workbench::ZoomCamera{std::pow(0.88, -wheel->delta.y / 48)});
    } else if (const auto* key = std::get_if<KeyDown>(&event.data)) {
        // A text field claims the keys that type into it.
        if (key->key == Key::f && key->modifiers == Modifiers{} && !key->repeat && !update.claimed)
            submit_(workbench::FrameSelection{});
    }
}

void CameraInput::move(Point to, const workbench::Workbench& workbench) {
    const double right = to.x - drag_->last.x, down = to.y - drag_->last.y;
    if (right == 0 && down == 0) return;
    drag_->last = to;
    switch (drag_->motion) {
        case Motion::orbit:
            return submit_(workbench::OrbitCamera{right / 4, down / 4}); // Degrees, as in usdview.
        case Motion::zoom:
            return submit_(workbench::ZoomCamera{std::exp(-0.002 * (right + down))});
        case Motion::pan: {
            // What the camera looks at follows the pointer.
            const auto& shown = runtime_.presentation();
            const auto node = shown.tree.find(viewport_);
            const auto box =
                std::ranges::find_if(shown.layout.boxes, [&](const auto& each) { return each.node == node; });
            if (box == shown.layout.boxes.end()) return;
            const auto size = box->visual_content_box().size;
            if (!(size.width > 0 && size.height > 0)) return;
            const auto units = workbench.view_height(double(size.width) / size.height) / size.height;
            return submit_(workbench::PanCamera{-right * units, down * units});
        }
    }
}

// Kumihimo claims every press on an ExternalTextureView, so `claimed` does not tell the scene from a control:
// kumihimo#650.
bool CameraInput::hits_scene(Point at) const {
    const auto& shown = runtime_.presentation();
    const auto hit = take(hit_test(shown.hit(), at)).target;
    if (!hit) return false;
    const auto scene = shown.tree.find(viewport_);
    for (const auto& box : shown.layout.boxes) {
        if (box.node != *hit) continue;
        // A text over the scene, such as the caption, takes no input of its own.
        const auto* node = shown.tree.get(*hit);
        return hit == scene ||
               (node->events.empty() && box.parent != no_layout_parent && shown.layout.boxes[box.parent].node == scene);
    }
    return false;
}

} // namespace kumiusd::ui
