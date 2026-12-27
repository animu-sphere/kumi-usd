#include <ui/dispatch.hpp>
#include <ui/timeline_panel.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;

namespace {

constexpr float limit = 1e7f;     // Of the fields for the range, in the view.
constexpr double max_stops = 1e6; // Of a slider in Kumihimo.

// The number that a person reads in the float, such as 12.1 instead of 12.1000003. Not needed once
// Kumihimo binds doubles: https://github.com/animu-sphere/kumihimo/issues/672
double as_written(float value) {
    std::array<char, 64> text{};
    const auto written = std::to_chars(text.data(), text.data() + text.size(), value);
    double result = value;
    std::from_chars(text.data(), written.ptr, result);
    return result;
}

// With at most two decimals, as in usdview.
std::string describe(double value) { return authoring::format_number(std::round(value * 100) / 100); }

} // namespace

TimelinePanel::TimelinePanel(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)), time_(number("time", "frame")),
      start_(number("range_start", "range-start")), end_(number("range_end", "range-end")),
      first_(runtime.state("timeline-first", 0.f)), last_(runtime.state("timeline-last", 1.f)),
      step_(runtime.state("timeline-step", 1.f)), still_(runtime.state("timeline-still", true)),
      play_label_(runtime.state("play-label", std::string("Play"))) {
    view_.command(
        "playback.toggle",
        take(runtime.command(authoring::Command("playback.toggle", "Play or stop").run([this](authoring::Change&) {
            submit_(workbench::SetPlaying{!playing_});
        }))));
    // These also run when show() sets a value, which is then the one shown.
    (void)runtime.on_accept(time_.value, [this](const float& value) {
        if (value != time_.shown_value) submit_(workbench::SetTime{as_written(value)});
    });
    (void)runtime.on_accept(start_.value, [this](const float& value) {
        if (value != start_.shown_value) submit_(workbench::SetPlaybackRange{{as_written(value), end_.shown}});
    });
    (void)runtime.on_accept(end_.value, [this](const float& value) {
        if (value != end_.shown_value) submit_(workbench::SetPlaybackRange{{start_.shown, as_written(value)}});
    });
    view_.value("play_label", play_label_).bind("still", still_);
    view_.bind("first", first_).bind("last", last_).bind("step", step_);
}

TimelinePanel::Number TimelinePanel::number(const std::string& name, const std::string& field) {
    Number result{.value = runtime_.state(name, 0.f),
                  .draft = runtime_.state(name + "_draft", take(runtime_.text_edit_state(""))),
                  .field = field};
    view_.bind(name, result.value).bind(name + "_draft", result.draft);
    return result;
}

authoring::Element TimelinePanel::compose() const { return take(view_.compose(placed_)); }

bool TimelinePanel::typing(const Number& number) const {
    const auto& text = number.draft.read().text;
    if (runtime_.focused() != number.field || text == number.shown_text) return false;
    float value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec != std::errc() || parsed.ptr != text.data() + text.size() || value != number.value.read();
}

bool TimelinePanel::show(const workbench::Workbench& workbench) {
    const auto range = workbench.stage() ? workbench.playback_range() : workbench::TimeRange{};
    float first = float(range.start), last = float(range.end);
    // The slider needs a range also when there is nothing to choose.
    const bool still = !(first < last);
    if (still) first = 0, last = 1;
    const auto step = still ? 1 : std::max(workbench.frame_length(), (double(last) - first) / max_stops * 1.001);
    playing_ = workbench.playing();
    const std::string play_label = playing_ ? "Stop" : "Play";

    bool same = first_.read() == first && last_.read() == last && step_.read() == float(step) &&
                still_.read() == still && play_label_.read() == play_label;
    std::array<bool, 3> writes{};
    const std::array numbers{&time_, &start_, &end_};
    const std::array values{workbench.time(), range.start, range.end};
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        auto& number = *numbers[i];
        const bool typed = typing(number); // Before the panel forgets what it showed.
        number.shown = values[i];
        number.shown_value =
            i == 0 ? std::clamp(float(values[i]), first, last) : std::clamp(float(values[i]), -limit, limit);
        if (!typed) number.shown_text = describe(values[i]);
        writes[i] = !typed && number.draft.read().text != number.shown_text;
        same &= !writes[i] && number.value.read() == number.shown_value;
    }
    if (same) return false;
    take(runtime_.update([&](authoring::Change& change) {
        change.set(first_, first);
        change.set(last_, last);
        change.set(step_, float(step));
        change.set(still_, still);
        change.set(play_label_, play_label);
        for (std::size_t i = 0; i < numbers.size(); ++i) {
            change.set(numbers[i]->value, numbers[i]->shown_value);
            if (writes[i]) change.set(numbers[i]->draft, take(runtime_.text_edit_state(numbers[i]->shown_text)));
        }
    }));
    return true;
}

bool TimelinePanel::handle(const kumihimo::InputEvent& event) {
    using kumihimo::Key;
    const auto* key = std::get_if<kumihimo::KeyDown>(&event.data);
    if (!key || key->modifiers != kumihimo::Modifiers{} || (key->key != Key::left && key->key != Key::right))
        return false;
    const auto focused = runtime_.focused();
    if ((focused && *focused != "play") || still_.read()) return false;
    submit_(workbench::StepTime{key->key == Key::right ? 1 : -1});
    return true;
}

} // namespace kumiusd::ui
