#pragma once

#include <inspection/observer.hpp>
#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/base/js/value.h>
#pragma warning(pop)
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace kumiusd::automation {

// One agent's way to the application: it asks for operations by name, with JSON in and out, in process. A transport
// only has to carry these. What the agent may do is up to Workbench::permissions(), which only the application sets.
//
// Operations, each with an object of arguments:
//   observe.session, observe.stage, observe.presentation    None.
//   observe.prims                                            As inspection::PrimQuery, with the kinds one by one.
//   observe.properties, .value, .metadata, .layers, .composition    `path`, and as inspection::Page.
//   observe.hydra_scenes                                     None.
//   observe.hydra_prims, .hydra_sources, .hydra_value        As inspection::HydraQuery.
//   observe.debug_flags                                      As inspection::FlagQuery.
//   observe.diagnostics                                      `after` and `count`.
//   command.list        None. The commands with their arguments, and what this agent may do with each.
//   command.run         `command`, its `arguments`, and `based_on`, the revision that the agent has seen, if it matters.
//   command.result      `request`: what became of a command that waited for a person.
//   command.withdraw    `request`: gives up one that still waits.
//
// A reply has either `result` or `error`, which has `why` and `reason`. `why` is "not_permitted", "unknown_operation",
// "busy" while too many requests wait, or
// one of inspection::Unavailable::Why. The outcome of a command that ran or was refused is a result: `outcome`,
// `revision` and `diagnostics`. Its outcome is "waiting" with a `request` while a person has to decide.
//
// Use it from the workbench's thread. What it borrows outlives it.
class Agent {
public:
    static constexpr std::size_t waiting_limit = 16; // More requests are refused.
    static constexpr std::size_t kept_results = 64;  // The oldest are forgotten.
    // Bytes of a request that a person has to decide about. A longer one is refused, since nobody could read it.
    static constexpr std::size_t readable_limit = 1000;

    Agent(workbench::Workbench&, const inspection::Observer&);
    ~Agent(); // Withdraws what waits.
    Agent(const Agent&) = delete;
    Agent& operator=(const Agent&) = delete;

    pxr::JsObject call(const std::string& operation, const pxr::JsObject& arguments);

    // For the person who decides. The request names the revision it was made at, so that approval holds only for the
    // stage that the agent and the person saw.
    struct Waiting {
        std::uint64_t id = 0;
        workbench::Request request;
        // The arguments as a person has to see them: all of them, as one line, without characters that would hide or
        // reorder others.
        std::string arguments;
    };
    const std::deque<Waiting>& waiting() const { return waiting_; }
    // Runs the request, or refuses it. The caller shows what came of it. It must still wait.
    workbench::Result decide(std::uint64_t id, bool approved);

    // Tells about each call, after it. One listener, as for the workbench.
    using Listener =
        std::function<void(const std::string& operation, const pxr::JsObject& arguments, const pxr::JsObject& reply)>;
    void report_to(Listener listener) { listener_ = std::move(listener); }
    // Tells about each command that was given to the workbench, so that the application can show it.
    using Shower = std::function<void(const workbench::Command&, const workbench::Result&)>;
    void show_with(Shower shower) { shower_ = std::move(shower); }

private:
    pxr::JsObject answer(const std::string& operation, const pxr::JsObject& arguments);
    pxr::JsObject run(const pxr::JsObject& arguments);
    workbench::Result execute(const workbench::Request&);
    std::deque<Waiting>::iterator find(std::uint64_t id);

    workbench::Workbench& workbench_;
    const inspection::Observer& observer_;
    std::uint64_t last_ = 0; // The last request that had to wait.
    std::deque<Waiting> waiting_;
    std::deque<std::pair<std::uint64_t, workbench::Result>> decided_;
    Listener listener_;
    Shower shower_;
};

} // namespace kumiusd::automation
