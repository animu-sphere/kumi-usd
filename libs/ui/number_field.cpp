#include <ui/dispatch.hpp>
#include <ui/number_field.hpp>
#include <charconv>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;

NumberField::NumberField(authoring::Runtime& runtime, authoring::LoadedView& view, const std::string& name,
                         std::string field, std::function<void(double)> entered)
    : runtime_(runtime), value_(runtime.state(name, 0.)),
      draft_(runtime.state(name + "_draft", take(runtime.text_edit_state("")))), field_(std::move(field)) {
    view.bind(name, value_).bind(name + "_draft", draft_);
    // This also runs when write() sets the value, which is then the one shown.
    (void)runtime.on_accept(value_, [this, entered = std::move(entered)](const double& value) {
        if (value != shown_) entered(value);
    });
}

bool NumberField::typing() const {
    const auto& text = draft_.read().text;
    if (runtime_.focused() != field_ || text == shown_text_) return false;
    double value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec != std::errc() || parsed.ptr != text.data() + text.size() || value != value_.read();
}

bool NumberField::follow(double value, std::string text) {
    const bool typed = typing(); // Before it forgets what it showed.
    shown_ = value;
    if (!typed) shown_text_ = std::move(text);
    writes_text_ = !typed && draft_.read().text != shown_text_;
    return writes_text_ || value_.read() != shown_;
}

void NumberField::write(authoring::Change& change) const {
    change.set(value_, shown_);
    if (writes_text_) change.set(draft_, take(runtime_.text_edit_state(shown_text_)));
}

void NumberField::revert(authoring::Change& change) const {
    if (draft_.read().text != shown_text_) change.set(draft_, take(runtime_.text_edit_state(shown_text_)));
}

} // namespace kumiusd::ui
