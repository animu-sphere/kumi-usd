#include <ui/dispatch.hpp>
#include <ui/timeline_panel.hpp>
#include <algorithm>
#include <cmath>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;

namespace {

constexpr double limit = 1e7;     // Of the fields for the range, in the view.
constexpr double max_stops = 1e6; // Of a slider in Kumihimo.

// With at most two decimals, as in usdview.
std::string describe(double value) { return authoring::format_number(std::round(value * 100) / 100); }

} // namespace

TimelinePanel::TimelinePanel(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      time_(runtime, view_, "time", "frame", [this](double value) { submit_(workbench::SetTime{value}); }),
      start_(runtime, view_, "range_start", "range-start",
             [this](double value) { submit_(workbench::SetPlaybackRange{{value, range_.end}}); }),
      end_(runtime, view_, "range_end", "range-end",
           [this](double value) { submit_(workbench::SetPlaybackRange{{range_.start, value}}); }),
      first_(runtime.state("timeline-first", 0.)), last_(runtime.state("timeline-last", 1.)),
      step_(runtime.state("timeline-step", 1.)), still_(runtime.state("timeline-still", true)),
      play_label_(runtime.state("play-label", std::string("Play"))) {
    view_.command(
        "playback.toggle",
        take(runtime.command(authoring::Command("playback.toggle", "Play or stop").run([this](authoring::Change&) {
            submit_(workbench::SetPlaying{!playing_});
        }))));
    view_.value("play_label", play_label_).bind("still", still_);
    view_.bind("first", first_).bind("last", last_).bind("step", step_);
}

authoring::Element TimelinePanel::compose() const { return take(view_.compose(placed_)); }

bool TimelinePanel::show(const workbench::Workbench& workbench) {
    const auto range = workbench.stage() ? workbench.playback_range() : workbench::TimeRange{};
    range_ = range;
    double first = range.start, last = range.end;
    // The slider needs a range also when there is nothing to choose.
    const bool still = !(first < last);
    if (still) first = 0, last = 1;
    const auto step = still ? 1. : std::max(workbench.frame_length(), (last - first) / max_stops * 1.001);
    playing_ = workbench.playing();
    const std::string play_label = playing_ ? "Stop" : "Play";

    bool same = first_.read() == first && last_.read() == last && step_.read() == step && still_.read() == still &&
                play_label_.read() == play_label;
    if (time_.follow(std::clamp(workbench.time(), first, last), describe(workbench.time()))) same = false;
    if (start_.follow(std::clamp(range.start, -limit, limit), describe(range.start))) same = false;
    if (end_.follow(std::clamp(range.end, -limit, limit), describe(range.end))) same = false;
    if (same) return false;
    take(runtime_.update([&](authoring::Change& change) {
        change.set(first_, first);
        change.set(last_, last);
        change.set(step_, step);
        change.set(still_, still);
        change.set(play_label_, play_label);
        for (const auto* field : {&time_, &start_, &end_}) field->write(change);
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
