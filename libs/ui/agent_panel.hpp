#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace kumiusd::ui {

// What agents may do, and the request that waits for a person to decide.
class AgentPanel {
public:
    // The oldest one that waits.
    struct Request {
        std::uint64_t id = 0;
        std::string command; // Its ID.
        workbench::Kind kind = workbench::Kind::view_state;
        std::string arguments; // As automation::Agent spells them for a person.
        std::size_t others = 0;
    };
    // An approval sooner than this after a request appeared is ignored, because it was meant for what was there before.
    static constexpr std::chrono::milliseconds reading_time{500};
    using Decide = std::function<void(std::uint64_t id, bool approved)>;

    // Construct it before the runtime mounts. `decide` is called while the runtime handles input, so it must only keep
    // the decision, to carry it out afterwards. The view is apps/kumi-usd/views/agent.kumihimo.
    AgentPanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Decide);
    AgentPanel(const AgentPanel&) = delete;
    AgentPanel& operator=(const AgentPanel&) = delete;

    // Call while the runtime composes.
    kumihimo::authoring::Element compose() const;
    // Shows where agents connect, which is empty while they cannot, what they may do, and what waits. False if the panel
    // already did.
    bool show(const std::string& name, const workbench::Permissions&, const std::optional<Request>&);
    // What a person chose since the last show(), if anything. Call after input.
    std::optional<workbench::Permissions> chosen() const;

private:
    workbench::Permissions read() const;

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    Decide decide_;
    workbench::Permissions shown_;
    std::uint64_t request_ = 0; // The one that is shown. 0 for none.
    std::chrono::steady_clock::time_point appeared_;
    kumihimo::Signal<bool> connectable_, reads_;
    std::array<kumihimo::Signal<std::string>, 3> kinds_; // In the order of workbench::Kind.
    kumihimo::Signal<std::string> address_, asked_, arguments_, others_;
};

} // namespace kumiusd::ui
