#pragma once

#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <string>

namespace kumiusd::ui {

// A number input's value and text, which follow a number of the workbench, except while a person types another one.
class NumberField {
public:
    // Binds `name` and `name`_draft in the view. Construct it before the runtime mounts. `entered` is called with a value
    // that a person set, while the runtime handles input. `field` is the control's ID.
    NumberField(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView&, const std::string& name,
                std::string field, std::function<void(double)> entered);
    NumberField(const NumberField&) = delete;
    NumberField& operator=(const NumberField&) = delete;

    // Takes in the workbench's number: within the control's limits, and as a text. True if the control must show it, by
    // write() in the runtime's next update.
    bool follow(double value, std::string text);
    void write(kumihimo::authoring::Change&) const;
    // Drops what is typed, for the text that was last shown.
    void revert(kumihimo::authoring::Change&) const;

private:
    // Whether the control has a text that was neither shown to it nor taken over as the value yet.
    bool typing() const;

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::Signal<double> value_;
    kumihimo::Signal<kumihimo::TextEditState> draft_;
    std::string field_;
    double shown_ = 0;
    std::string shown_text_;
    bool writes_text_ = false;
};

} // namespace kumiusd::ui
