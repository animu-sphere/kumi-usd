#pragma once

#include <string>
#include <utility>
#include <variant>

namespace kumiusd::inspection {

// Why something is not there to observe.
struct Unavailable {
    enum class Why {
        invalid,     // The request makes no sense.
        missing,     // Nothing is there, such as no prim at a path.
        outdated,    // The stage has changed, so that the rest would not fit what came before. Start again.
        unmeasured,  // Not known yet. A later frame can bring it.
        unsupported, // Nothing here can tell, whatever happens.
    };
    Why why;
    std::string reason; // In the application's own words, without any text of an asset.
};

// What was observed, or why it is not available.
template<class T> class Observed {
public:
    Observed(T value) : content_(std::move(value)) {}
    Observed(Unavailable why) : content_(std::move(why)) {}

    explicit operator bool() const { return std::holds_alternative<T>(content_); }
    // Only if it is available. Throws otherwise.
    const T& operator*() const { return std::get<T>(content_); }
    const T* operator->() const { return &**this; }
    // Only if it is not. Throws otherwise.
    const Unavailable& unavailable() const { return std::get<Unavailable>(content_); }

private:
    std::variant<T, Unavailable> content_;
};

} // namespace kumiusd::inspection
