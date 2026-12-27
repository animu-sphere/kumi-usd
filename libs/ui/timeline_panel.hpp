#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <string>

namespace kumiusd::ui {

// The Play button, a slider over the playback range, and fields for the time and the ends of that range. Shows the
// workbench's state, and changes it only by submitting commands.
class TimelinePanel {
public:
    using Submit = std::function<void(workbench::Command)>;

    // Registers the panel's states and commands, so construct it before the runtime mounts. `submit` is called while
    // the runtime handles input, so it must only keep the command, for execution afterwards. The view is
    // apps/kumi-usd/views/timeline.kumihimo.
    TimelinePanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Submit);
    TimelinePanel(const TimelinePanel&) = delete;
    TimelinePanel& operator=(const TimelinePanel&) = delete;

    // Call while the runtime composes. Reads only the runtime.
    kumihimo::authoring::Element compose() const;
    // Shows the workbench's current state, except in a field that is being typed into. False if the panel already did.
    bool show(const workbench::Workbench&);
    // Give it every event before the runtime, which would move the focus by the arrows. Left and Right step through the
    // frames, unless a control other than the Play button has the focus. True if it took the event.
    bool handle(const kumihimo::InputEvent&);

private:
    // A number that Kumihimo's controls set as a float, with the text of its field.
    struct Number {
        kumihimo::Signal<float> value;
        kumihimo::Signal<kumihimo::TextEditState> draft;
        std::string field;     // The control's ID.
        double shown = 0;      // What the workbench had when it was last shown.
        float shown_value = 0; // As the controls have it, within their limits.
        std::string shown_text = {};
    };
    Number number(const std::string& name, const std::string& field);
    // Whether the field has a text that is neither shown by the panel nor taken over as the value yet.
    bool typing(const Number&) const;

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    kumihimo::authoring::ViewScope placed_;
    Submit submit_;
    bool playing_ = false;
    Number time_, start_, end_;
    kumihimo::Signal<float> first_, last_, step_; // The slider's.
    kumihimo::Signal<bool> still_;                // There are no frames to choose from.
    kumihimo::Signal<std::string> play_label_;    // What the button does next.
};

} // namespace kumiusd::ui
