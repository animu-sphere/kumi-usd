#include <ui/dispatch.hpp>
#include <ui/pick_input.hpp>
#include <utility>

namespace kumiusd::ui {

using namespace kumihimo;

void PickInput::handle(const InputEvent& event, const authoring::RuntimeUpdate& update,
                       const workbench::Workbench& workbench) {
    const auto points_at = [&](std::optional<Point> position) {
        if (position != std::exchange(pointer_, position)) outdated_ = true;
    };
    const auto bit = [](PointerButton button) { return 1u << unsigned(button); };
    if (const auto* press = std::get_if<PointerDown>(&event.data)) {
        held_ |= bit(press->button);
        points_at({});
        if (update.claimed || press->modifiers.alt || press->button != PointerButton::primary || !workbench.stage())
            return;
        const auto at = position_in_view(press->position);
        if (!at || !can_pick_()) return;
        const auto gesture = press->modifiers.shift     ? workbench::PickGesture::add
                             : press->modifiers.control ? workbench::PickGesture::toggle
                                                        : workbench::PickGesture::replace;
        if (auto command = workbench.select_picked(pick_(at->x, at->y), gesture)) submit_(std::move(*command));
    } else if (const auto* motion = std::get_if<PointerMove>(&event.data)) {
        points_at(update.claimed || held_ ? std::nullopt : std::optional(motion->position));
    } else if (const auto* release = std::get_if<PointerUp>(&event.data)) {
        held_ &= ~bit(release->button);
    } else if (std::holds_alternative<PointerCancel>(event.data)) {
        held_ = 0;
        points_at({});
    }
}

const std::vector<std::string>& PickInput::under_pointer(const workbench::Workbench& workbench) {
    if (workbench.prim_info() != std::exchange(shown_, workbench.prim_info()) ||
        workbench.revision() != std::exchange(revision_, workbench.revision()))
        outdated_ = true;
    if (!std::exchange(outdated_, false)) return lines_;
    lines_.clear();
    const auto at = shown_ && pointer_ ? position_in_view(*pointer_) : std::nullopt;
    if (!at || !can_pick_()) return lines_;
    if (const auto hit = pick_(at->x, at->y)) lines_ = workbench::describe(workbench.stage(), *hit, workbench.time());
    return lines_;
}

std::optional<Point> PickInput::position_in_view(Point at) const {
    const auto box = content_box(runtime_, viewport_);
    if (!box) return {};
    const Point result{(at.x - box->origin.x) / box->size.width, (at.y - box->origin.y) / box->size.height};
    if (!(result.x >= 0 && result.x < 1 && result.y >= 0 && result.y < 1)) return {};
    return result;
}

} // namespace kumiusd::ui
