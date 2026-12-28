#include "../application.hpp"
#include <ui/dispatch.hpp>
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace kumiusd {

namespace authoring = kumihimo::authoring;
using ui::take;

void Application::listen(bool now) {
    connection.reset();
    if (now) {
        try {
            // A posted message ends the wait of window.poll(), and also reaches a window that waits by itself.
            connection.emplace(*runtime, agent, agents_name,
                               [window = window.handle()] { PostMessageW(window, WM_NULL, 0, 0); });
        } catch (const std::runtime_error& error) {
            show_diagnostics({{usd::Diagnostic::Severity::error, error.what()}}, Origin::application);
        }
    }
    take(runtime->update([&](authoring::Change& change) { change.set(*listening, connection.has_value()); }));
    changed = true;
    show_agents();
}

void Application::decide_for_agents() {
    if (std::exchange(switch_listening, false)) listen(!connection);
    if (const auto chosen = agent_panel->chosen()) workbench.grant(*chosen);
    for (const auto& [id, approved] : std::exchange(decisions, {}))
        if (std::ranges::find(agent.waiting(), id, &automation::Agent::Waiting::id) != agent.waiting().end())
            agent.decide(id, approved);
    show_agents();
}

void Application::answer_agents() {
    if (!connection) return;
    try {
        if (connection->answer()) show_agents();
    } catch (const std::exception& error) { // The agent was told that its request failed.
        show_diagnostics({{usd::Diagnostic::Severity::error, error.what()}}, Origin::application);
        show_agents();
    }
}

void Application::show_agents() {
    std::optional<ui::AgentPanel::Request> next;
    if (const auto& waiting = agent.waiting(); !waiting.empty()) {
        const auto& [id, asked, arguments] = waiting.front();
        next = {id, std::string(workbench::id(asked.command)), workbench::kind(asked.command), arguments,
                waiting.size() - 1};
    }
    changed |= agent_panel->show(connection ? agents_name : std::string(), workbench.permissions(), next);
}

} // namespace kumiusd
