#include <ui/dispatch.hpp>
#include <algorithm>
#include <iterator>
#include <optional>

namespace kumiusd::ui {

namespace {

using Data = decltype(kumihimo::InputEvent::data);

std::optional<Data> meaning(const kumihimo::KeyDown& key, bool editing) {
    using namespace kumihimo;
    if (key.modifiers.alt || key.modifiers.super) return {};
    const bool plain = key.modifiers == Modifiers{};
    const auto navigate = [&](Direction direction) {
        return plain ? std::optional<Data>(Navigate{direction, key.repeat}) : std::nullopt;
    };
    switch (key.key) {
        case Key::tab:
            if (key.modifiers.control) return {};
            return key.modifiers.shift ? Data(FocusPrevious{}) : Data(FocusNext{});
        case Key::enter:
        case Key::space:
            // The command may read Control and Shift, for example to select several rows.
            return editing || key.repeat ? std::nullopt : std::optional<Data>(Activate{key.modifiers});
        case Key::escape:
            return plain ? std::optional<Data>(Cancel{}) : std::nullopt;
        case Key::up:
            return navigate(Direction::up);
        case Key::down:
            return navigate(Direction::down);
        case Key::left:
            return navigate(Direction::left);
        case Key::right:
            return navigate(Direction::right);
        default:
            return {};
    }
}

} // namespace

kumihimo::authoring::RuntimeUpdate dispatch(kumihimo::authoring::Runtime& runtime, const kumihimo::InputEvent& event) {
    using namespace kumihimo;
    const bool pointer =
        std::holds_alternative<PointerMove>(event.data) || std::holds_alternative<PointerDown>(event.data) ||
        std::holds_alternative<PointerUp>(event.data) || std::holds_alternative<PointerCancel>(event.data) ||
        std::holds_alternative<Scroll>(event.data);
    const auto source = pointer ? CommandSource::pointer : CommandSource::keyboard;
    auto update = take(runtime.dispatch(event, source));
    const auto* key = std::get_if<KeyDown>(&event.data);
    if (!key || update.consumed) return update;
    const auto translated = meaning(*key, runtime.editing());
    if (!translated) return update;
    auto next = take(runtime.dispatch({event.timestamp, *translated}, source));
    next.replaced |= update.replaced;
    next.executions.insert(next.executions.begin(), std::make_move_iterator(update.executions.begin()),
                           std::make_move_iterator(update.executions.end()));
    next.diagnostics.insert(next.diagnostics.begin(), update.diagnostics.begin(), update.diagnostics.end());
    return next;
}

bool placed(const kumihimo::authoring::Runtime& runtime, std::string_view id) {
    return runtime.presentation().tree.find(id).has_value();
}

std::optional<kumihimo::Rect> content_box(const kumihimo::authoring::Runtime& runtime, std::string_view id) {
    const auto& shown = runtime.presentation();
    const auto node = shown.tree.find(id);
    const auto box = std::ranges::find_if(shown.layout.boxes, [&](const auto& each) { return each.node == node; });
    if (box == shown.layout.boxes.end()) return {};
    const auto content = box->visual_content_box();
    if (!(content.size.width > 0 && content.size.height > 0)) return {};
    return content;
}

bool resizes_column(const kumihimo::authoring::Runtime& runtime, kumihimo::Point pointer) {
    auto control = runtime.captured();
    if (!control) control = runtime.press_target(pointer);
    return control && control->find("-resize-") != std::string::npos; // As Kumihimo names the borders of headers.
}

} // namespace kumiusd::ui
