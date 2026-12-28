#include <ui/camera_panel.hpp>
#include <ui/dispatch.hpp>
#include <algorithm>
#include <cmath>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::Clipping;

namespace {

// With three decimals, as in usdview, or for a small number with three digits.
std::string describe(double value) {
    const auto digits = value > 0 && value < 1 ? 2 - std::floor(std::log10(value)) : 3;
    const auto scale = std::pow(10., digits);
    return authoring::format_number(std::round(value * scale) / scale);
}

} // namespace

CameraPanel::CameraPanel(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      open_(runtime.state("camera-panel-open", false)), perspective_(runtime.state("camera-perspective", true)),
      near_given_(runtime.state("camera_near_given", false)), far_given_(runtime.state("camera_far_given", false)),
      aspect_locked_(runtime.state("camera_aspect_locked", false)),
      fov_(runtime, view_, "fov", "camera-fov",
           [this](double degrees) { submit_(workbench::SetFieldOfView{degrees}); }),
      near_(runtime, view_, "near", "camera-near", [this](double plane) { give(&Clipping::near_plane, plane); }),
      far_(runtime, view_, "far", "camera-far", [this](double plane) { give(&Clipping::far_plane, plane); }),
      aspect_(runtime, view_, "aspect", "camera-aspect",
              [this](double ratio) { submit_(workbench::LockAspect{ratio}); }) {
    const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run) {
        view_.command(id, take(runtime_.command(authoring::Command(id, label).run(std::move(run)))));
    };
    // What holds changes only when show() finds that the workbench took it. A plane is first given where it is.
    command("camera.give_near", "Override Near", [this](authoring::Change&) {
        give(&Clipping::near_plane, clipping_.near_plane ? std::nullopt : std::optional(near_shown_));
    });
    command("camera.give_far", "Override Far", [this](authoring::Change&) {
        give(&Clipping::far_plane, clipping_.far_plane ? std::nullopt : std::optional(far_shown_));
    });
    command("camera.lock_aspect", "Aspect Ratio", [this](authoring::Change&) {
        submit_(workbench::LockAspect{aspect_locked_.read() ? std::nullopt : std::optional(aspect_shown_)});
    });
    command("camera.close_panel", "Close", [this](authoring::Change& change) {
        change.set(open_, false);
        for (const auto* field : {&fov_, &near_, &far_, &aspect_}) field->revert(change);
    });
    view_.bind("open", open_).bind("perspective", perspective_);
    view_.bind("near_given", near_given_).bind("far_given", far_given_).bind("aspect_locked", aspect_locked_);
}

authoring::Element CameraPanel::compose() const { return take(view_.compose(placed_)); }

void CameraPanel::give(std::optional<double> Clipping::* plane, std::optional<double> distance) {
    auto next = clipping_;
    next.*plane = distance;
    submit_(workbench::SetClipping{next});
}

bool CameraPanel::place() {
    const auto view = content_box(runtime_, "viewport"), panel = content_box(runtime_, "camera-panel");
    if (!view || !panel || runtime_.panel_position("camera-panel")) return false;
    const kumihimo::Point at{view->origin.x + 8,
                             view->origin.y + std::max(0.f, (view->size.height - panel->size.height) / 2)};
    take(runtime_.update([&](authoring::Change& change) { change.place_panel("camera-panel", at); }));
    return true;
}

bool CameraPanel::show(const workbench::Workbench& workbench) {
    // While it is closed, nothing needs the view, which may have to be measured. The next frame settles the stage.
    if (!open_.read() || !workbench.stage() || !workbench.settled()) return false;
    const bool placed = place();
    const auto camera = workbench.camera();
    const auto planes = camera.GetClippingRange();
    clipping_ = workbench.display().clipping;
    near_shown_ = planes.GetMin();
    far_shown_ = planes.GetMax();
    aspect_shown_ = std::clamp(double(camera.GetAspectRatio()), workbench::least_aspect, workbench::greatest_aspect);
    const bool aspect_locked = workbench.display().aspect.has_value();
    const bool perspective = camera.GetProjection() == pxr::GfCamera::Perspective;
    const double fov = perspective ? camera.GetFieldOfView(pxr::GfCamera::FOVVertical) : workbench::default_fov;
    const bool near_given = clipping_.near_plane.has_value(), far_given = clipping_.far_plane.has_value();

    bool same = perspective_.read() == perspective && near_given_.read() == near_given &&
                far_given_.read() == far_given && aspect_locked_.read() == aspect_locked;
    const auto follow = [&](NumberField& field, double value, double least, double greatest) {
        if (field.follow(std::clamp(value, least, greatest), describe(value))) same = false;
    };
    follow(fov_, fov, workbench::least_fov, workbench::greatest_fov);
    follow(near_, near_shown_, workbench::nearest_plane, workbench::farthest_plane);
    follow(far_, far_shown_, workbench::nearest_plane, workbench::farthest_plane);
    follow(aspect_, aspect_shown_, workbench::least_aspect, workbench::greatest_aspect);
    if (same) return placed;
    take(runtime_.update([&](authoring::Change& change) {
        change.set(perspective_, perspective);
        change.set(near_given_, near_given);
        change.set(far_given_, far_given);
        change.set(aspect_locked_, aspect_locked);
        for (const auto* field : {&fov_, &near_, &far_, &aspect_}) field->write(change);
    }));
    return true;
}

} // namespace kumiusd::ui
