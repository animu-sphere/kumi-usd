#pragma once

#include <kumihimo/ui/runtime.hpp>
#include <stdexcept>
#include <string>
#include <utility>

namespace kumiusd::ui {

// The value of a Kumihimo result. Throws its diagnostics if it has none.
template<class T> T take(kumihimo::Result<T> result) {
    if (!result) {
        std::string message = "Kumihimo rejected an update";
        for (const auto& error : result.diagnostics)
            message += "\n  " + error.code + " at " + error.path + ": " + error.message;
        throw std::runtime_error(message);
    }
    return std::move(*result.value);
}

// Gives the runtime one event from the window. A key that no control takes then acts as what it means for focus: Tab
// and the arrows move it, Enter and Space activate, and Escape cancels.
kumihimo::authoring::RuntimeUpdate dispatch(kumihimo::authoring::Runtime&, const kumihimo::InputEvent&);

} // namespace kumiusd::ui
