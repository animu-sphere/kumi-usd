#include "checks.hpp"
#include "agent_client.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <future>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <variant>
#include <vector>
#include <automation/command_trace.hpp>
#include <automation/json_line.hpp>
#include <kumihimo/agent_rpc/mcp.hpp>

namespace kumiusd::native {

pxr::JsObject AgentClient::operator()(const std::string& tool, const pxr::JsObject& arguments) {
    using pxr::JsObject, pxr::JsValue;
    const auto line = automation::write_line(JsObject{
        {"jsonrpc", JsValue("2.0")},
        {"id", JsValue(1)},
        {"method", JsValue("tools/call")},
        {"params", JsObject{{"name", JsValue(tool)},
                            {"arguments", arguments},
                            {"_meta", JsObject{{"io.modelcontextprotocol/protocolVersion",
                                                JsValue(std::string(kumihimo::agent_rpc::mcp::protocol_version))},
                                               {"io.modelcontextprotocol/clientCapabilities", JsObject{}}}}}}});
    auto reply = std::async(std::launch::async, [&] {
        std::istringstream in(line + '\n');
        std::ostringstream out;
        kumihimo::agent_rpc::mcp::relay(agent::address(app_.agents_name), in, out);
        return out.str();
    });
    while (reply.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) { // Turns of the main loop.
        app_.window.poll(false);
        app_.dispatch_input();
        app_.settle();
        app_.answer_agents();
        if (app_.changed) app_.frame();
    }
    return automation::read_line(reply.get()).at("result").GetJsObject().at("structuredContent").GetJsObject();
}

std::string told(const pxr::JsObject& reply, const char* member) {
    return reply.contains(member) ? reply.at(member).GetString() : std::string();
}

// An agent connects from outside, and a person grants and approves with the mouse.
void check_agent(Application& app) {
    using pxr::JsObject, pxr::JsValue;
    app.agents_name = "test-" + std::to_string(GetCurrentProcessId());
    AgentClient call(app);
    expect(told(call("observe_session"), "reason") == "not_running", "no agent can connect at first");
    choose(app, "menus-agent", "listen");
    expect(app.connection && app.frame(), "the menu lets agents connect");
    expect(told(call("observe_session"), "reason") == "not_permitted", "an agent may do nothing at first");
    const auto time = app.workbench.time();
    const auto to = [](double value) {
        return JsObject{{"command", JsValue("time.set")}, {"arguments", JsObject{{"time", JsValue(value)}}}};
    };
    expect(told(call("command_run", to(time + 1)), "outcome") == "refused" && app.workbench.time() == time,
           "an agent without permission changes nothing");
    for (const char* id : {"agent-reads", "agent-view-state-option-ask"}) {
        click(app, id);
        app.dispatch_input();
        expect(app.frame(), "a frame after a permission presents");
    }
    expect(app.workbench.permissions() ==
               workbench::Permissions{.read = true, .view_state = workbench::Permission::ask},
           "a person grants permissions");
    expect(call("observe_session").contains("time") && !call("observe_presentation").contains("reason"),
           "an agent observes the window");
    expect(call("ui_query").at("nodes").GetJsArray().empty() &&
               told(call("ui_act", {{"command", JsValue("app.quit")}}), "status").empty() && !app.window.closed(),
           "an agent neither sees nor operates the user interface");
    expect(told(call("command_run", to(time + 1)), "outcome") == "waiting" && app.workbench.time() == time,
           "a request waits for a person");
    std::this_thread::sleep_for(ui::AgentPanel::reading_time);
    expect(app.frame(), "a request presents");
    click(app, "agent-approve");
    app.dispatch_input();
    expect(app.agent.waiting().empty() && app.workbench.time() == time + 1, "an approved request runs");
    expect(told(call("command_result", {{"request", JsValue(1)}}), "outcome") == "succeeded",
           "an agent learns that its request ran");
    choose(app, "menus-agent", "listen");
    expect(!app.connection && told(call("observe_session"), "reason") == "not_running", "the menu ends connections");
    app.workbench.grant({});
    require(app.workbench, workbench::SetTime{time});
    app.show_agents();
    app.settle();
    expect(app.frame(), "a frame without agents presents");
}

// What a person did can be repeated by another run of the application, and leads to the same state.
void check_trace(Options options) {
    const auto trace = std::filesystem::temp_directory_path() /
                       (L"kumi-usd-trace-" + std::to_wstring(GetCurrentProcessId()) + L".jsonl");
    options.trace = trace;
    std::optional<win32::Capture> image;
    std::optional<hydra::View> view;
    pxr::SdfPathVector selection;
    double time = 0;
    std::vector<workbench::RendererSetting> settings;
    {
        Application app(options);
        app.window.poll(false);
        expect(app.frame(), "a recorded frame presents");
        app.workbench.advance(0.5);
        app.settle();
        expect(app.frame(), "a recorded frame presents");
        click(app, "play");
        choose(app, "view-menus-display", "info");
        settings = app.workbench.renderer()->settings();
        const auto flag =
            std::ranges::find_if(settings, [](const auto& each) { return std::holds_alternative<bool>(each.value); });
        expect(flag != settings.end(), "the renderer has a setting that is on or off");
        app.requested.push_back(workbench::SetRendererSettings{{{flag->key, !std::get<bool>(flag->value)}}});
        app.requested.push_back(workbench::SelectPrims{{pxr::SdfPath("/World/Ground")}});
        app.requested.push_back(workbench::FrameSelection{});
        app.execute_requested();
        {
            // An agent in process turns the camera, after a person has agreed, and reads what the window shows.
            using pxr::JsObject, pxr::JsValue;
            automation::Agent agent(app.workbench, app.observer);
            const JsObject orbit{{"command", JsValue("camera.orbit")},
                                 {"arguments", JsObject{{"left", JsValue(20)}, {"up", JsValue(10)}}}};
            app.workbench.grant({.read = true, .view_state = workbench::Permission::ask});
            const auto before = view_of(app.workbench);
            agent.call("command.run", orbit);
            expect(view_of(app.workbench) == before && agent.waiting().size() == 1, "an agent waits for approval");
            expect(agent.decide(agent.waiting().front().id, true).outcome == workbench::Outcome::succeeded &&
                       !(view_of(app.workbench) == before),
                   "an approved agent turns the camera");
            app.settle();
            expect(app.frame(), "a frame after an agent's command presents");
            const auto session = agent.call("observe.session", {});
            const auto presentation = agent.call("observe.presentation", {});
            expect(session.contains("result") && presentation.contains("result") &&
                       session.at("result").GetJsObject().at("frame").GetJsObject().contains("id") &&
                       !session.at("result").GetJsObject().at("renderer").GetJsObject().contains("unavailable") &&
                       presentation.at("result").GetJsObject().at("frames").GetUInt64() > 0,
                   "an agent reads what the window shows");
            app.workbench.grant({});
        }
        app.requested.push_back(workbench::SelectPrims{{pxr::SdfPath("/Nowhere")}});
        app.execute_requested();
        settings = app.workbench.renderer()->settings();
        view = view_of(app.workbench);
        selection = app.workbench.selection();
        time = app.workbench.time();
        image = still_image(app);
        expect(!app.workbench.playing() && time > 0 && app.recorder && !app.recorder->failed(),
               "a session is recorded");
        expect_no_errors(app, "while commands are recorded");
        check_agent(app);
        expect_no_errors(app, "while an agent is connected");
    }
    options.trace.clear();
    const auto entries = automation::read_trace(trace);
    std::filesystem::remove(trace);
    expect(entries.size() == 13 && entries.front().request.source == Source::command_line && entries.front().input &&
               std::get<workbench::UseRenderer>(entries[2].request.command).renderer == options.renderer &&
               entries[9].request.source == Source::person && entries[8].request.source == Source::agent &&
               entries[8].request.approved && entries[8].permission == workbench::Permission::ask &&
               entries[9].result.outcome == workbench::Outcome::refused &&
               entries[10].result.outcome == workbench::Outcome::refused,
           "the trace has every command with its source and result");
    Application app(options);
    expect(app.repeat(entries, options.stage).empty(), "repeated commands go as recorded");
    expect(view_of(app.workbench) == *view && app.workbench.selection() == selection && app.workbench.time() == time &&
               !app.workbench.playing() && app.workbench.prim_info() &&
               app.workbench.renderer()->settings() == settings,
           "repeated commands lead to the same state");
    const auto repeated = still_image(app);
    expect(repeated.extent.width == image->extent.width && repeated.pixels == image->pixels,
           "repeated commands lead to the same image");
    expect_no_errors(app, "while commands are repeated");
}

} // namespace kumiusd::native
