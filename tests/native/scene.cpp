#include "native.hpp"
#include "agent_client.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <files.hpp>
#include <automation/command_text.hpp>
#include <automation/command_trace.hpp>
#include <automation/json_line.hpp>
#include <ui/dispatch.hpp>
#include <win32/image_output.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/getenv.h>
#pragma warning(pop)
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace kumiusd::native {

namespace authoring = kumihimo::authoring;
using ui::take;

namespace {

// What a window shows after a step, as an agent would read it, and the image in the view.
struct SceneState {
    pxr::JsObject session, properties;
    win32::Capture image;
};

// One operation, as a person does it with mouse and keyboard, and as an agent asks for it.
struct SceneStep {
    std::string name;
    bool changes_view = false;
    std::function<void(Application&)> by_person;
    std::string command;
    std::function<pxr::JsObject()> arguments = [] { return pxr::JsObject{}; }; // Called when it is this step's turn.
};

} // namespace

void scene_test(Options options) {
    using pxr::JsArray, pxr::JsObject, pxr::JsValue;
    const auto subject = options.subject;
    const auto path = JsValue(subject.GetString());
    const auto name = subject.GetName();
    const auto text = [](const JsValue& value) { return automation::write_line(value); };
    // A transport may write 1.0 as 1, so numbers are compared by their value.
    const std::function<JsValue(const JsValue&)> plain = [&](const JsValue& value) {
        if (value.IsInt() || value.IsUInt64()) return JsValue(value.GetReal());
        if (value.IsArray()) {
            JsArray result;
            for (const auto& each : value.GetJsArray()) result.push_back(plain(each));
            return JsValue(result);
        }
        if (!value.IsObject()) return value;
        JsObject result;
        for (const auto& [key, each] : value.GetJsObject()) result[key] = plain(each);
        return JsValue(result);
    };
    // Without the frames, which each window counts for itself.
    const auto comparable = [&](const JsObject& reply) {
        auto result = plain(automation::read_line(text(reply))).GetJsObject();
        result.erase("frame");
        return result;
    };
    const auto directory = options.scene_test;
    std::filesystem::create_directories(directory);
    expect(std::filesystem::is_empty(directory), "the output directory is empty");

    float scale = 1; // Of the window: physical pixels for each logical one.
    const auto window_of = [&](const char* who) {
        options.trace = directory / (std::string(who) + ".jsonl");
        // Also for the person, since the row about agents takes some of the view's height.
        options.agents = "test-" + std::to_string(GetCurrentProcessId());
        auto app = std::make_unique<Application>(options);
        app->choose_stage = [&] { return path_of(options.stage); };
        app->window.poll(false);
        expect(app->connection && app->frame(), "the window lets agents connect");
        scale = app->window.scale();
        if (pxr::TfGetenvBool("HGIVULKAN_DEBUG", false)) expect_validation(*app);
        return app;
    };
    const auto shows = [](Application& app) {
        app.dispatch_input();
        app.settle();
        expect(app.frame(), "a step presents");
    };
    // Scrolls as a person would to reach a row.
    const auto click_row = [&](Application& app, const std::string& list, const std::string& key) {
        take(app.runtime->update([&](authoring::Change& change) { change.reveal_item(list, key); }));
        shows(app);
        click(app, list + "-item-" + key);
    };
    const auto drag = [](Application& app, LONG right, LONG down) {
        const auto [x, y] = center(app, "viewport");
        const auto alt = [](BYTE state) {
            std::array<BYTE, 256> keys{};
            keys[VK_MENU] = state;
            SetKeyboardState(keys.data());
        };
        alt(0x80);
        SendMessageW(app.window.handle(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
        SendMessageW(app.window.handle(), WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x + right, y + down));
        SendMessageW(app.window.handle(), WM_LBUTTONUP, 0, MAKELPARAM(x + right, y + down));
        alt(0);
    };

    // What the agent found out by reading, for its later steps.
    std::string property;
    pxr::SdfPath picked; // By the person: an agent cannot pick, but can select what a person points at.
    const auto of_subject = [&](bool loaded) {
        return JsObject{{"paths", JsArray{path}}, {"loaded", JsValue(loaded)}};
    };
    const std::vector<SceneStep> steps{
        {"open", false, [](Application& app) { choose(app, "menus-file", "open"); }, "stage.open",
         [&] { return JsObject{{"path", JsValue(options.stage)}}; }},
        {"search", false,
         [&](Application& app) {
             click(app, "prim-search");
             for (const char unit : name) SendMessageW(app.window.handle(), WM_CHAR, WPARAM(unit), 1);
         },
         "prims.search", [&] { return JsObject{{"text", JsValue(name)}}; }},
        {"select", false, [&](Application& app) { click_row(app, "prims", subject.GetString()); }, "selection.set",
         [&] { return JsObject{{"paths", JsArray{path}}}; }},
        {"frame", true, [](Application& app) { choose(app, "view-menus-camera", "frame"); }, "camera.frame"},
        {"end search", false,
         [](Application& app) {
             click(app, "prim-search");
             press(app, VK_ESCAPE, {});
         },
         "prims.search"},
        {"orbit", true, [&](Application& app) { drag(app, 80, 40); }, "camera.orbit",
         [&] {
             const auto degrees = [&](int pixels) { return JsValue(double(pixels / scale) / 4); }; // As a drag does.
             return JsObject{{"left", degrees(80)}, {"up", degrees(40)}};
         }},
        {"zoom", true,
         [](Application& app) {
             auto at = center(app, "viewport");
             ClientToScreen(app.window.handle(), &at);
             SendMessageW(app.window.handle(), WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(at.x, at.y));
         },
         "camera.zoom", [] { return JsObject{{"factor", JsValue(0.88)}}; }},
        {"variant", true,
         [&](Application& app) {
             const auto box = "variant-" + subject.GetString() + "-" + options.variant_set;
             click(app, box);
             shows(app);
             click(app, box + "-option-" + options.variant);
         },
         "variant.set",
         [&] {
             return JsObject{
                 {"prim", path}, {"variant_set", JsValue(options.variant_set)}, {"variant", JsValue(options.variant)}};
         }},
        {"unload", true, [](Application& app) { choose(app, "menus-edit", "unload"); }, "prims.load",
         [&] { return of_subject(false); }},
        {"load", true, [](Application& app) { choose(app, "menus-edit", "load"); }, "prims.load",
         [&] { return of_subject(true); }},
        // Not before the variant, which the inspector offers only while no property is selected.
        {"inspect", false,
         [&](Application& app) { click_row(app, "properties", app.workbench.property_rows()->rows.front().name); },
         "property.select", [&] { return JsObject{{"name", JsValue(property)}}; }},
        {"pick", false, [](Application& app) { click_scene(app, 0.5, 0.5); }, "selection.set",
         [&] { return JsObject{{"paths", JsArray{JsValue(picked.GetString())}}}; }},
        {"deselect", true, [](Application& app) { click_scene(app, 0.5, 0.5, MK_CONTROL); }, "selection.set"},
        {"reload", false, [](Application& app) { choose(app, "menus-file", "reload"); }, "stage.reload"},
        {"reset", true, [](Application& app) { choose(app, "view-menus-camera", "reset"); }, "camera.reset"},
        {"background", true, [](Application& app) { choose(app, "view-menus-display", "background", "white"); },
         "view.background", [] { return JsObject{{"background", JsValue("white")}}; }},
        // No control offers this one, so the person's goes in where those of the controls do.
        {"missing variant", false,
         [&](Application& app) {
             app.requested.push_back(workbench::SetVariant{subject, options.variant_set, "no such variant"});
             app.execute_requested();
         },
         "variant.set",
         [&] {
             return JsObject{{"prim", path},
                             {"variant_set", JsValue(options.variant_set)},
                             {"variant", JsValue("no such variant")}};
         }},
    };
    // Read once at the end, where both windows have the same stage.
    const std::vector<std::pair<std::string, JsObject>> observations{
        {"stage", {}},
        {"properties", {{"path", path}}},
        {"metadata", {{"path", path}}},
        {"layers", {{"path", path}}},
        {"composition", {{"path", path}}},
    };
    // All prims, page by page.
    const auto all_prims = [&](const std::function<JsObject(const JsObject&)>& read) {
        std::vector<std::string> paths;
        JsObject query{{"count", JsValue(1000)}};
        while (true) {
            const auto page = read(query);
            expect(page.contains("rows"), "a page of prims can be read");
            for (const auto& row : page.at("rows").GetJsArray())
                paths.push_back(row.GetJsObject().at("asset").GetJsObject().at("path").GetString());
            const auto& asset = page.at("asset").GetJsObject();
            if (!asset.contains("next")) return paths;
            query = asset.at("next").GetJsObject();
        }
    };

    std::vector<SceneState> states;
    std::vector<JsObject> observed;
    std::vector<std::string> prims;
    {
        const auto window = window_of("person");
        auto& app = *window;
        const auto read = [&](const std::string& operation, const JsObject& arguments) {
            const auto own = app.workbench.permissions();
            app.workbench.grant({.read = true});
            const auto reply = app.agent.call("observe." + operation, arguments);
            app.workbench.grant(own);
            expect(reply.contains("result"), "the person's window can be read: " + text(reply));
            return reply.at("result").GetJsObject();
        };
        for (const auto& step : steps) {
            step.by_person(app);
            shows(app);
            auto image = still_image(app);
            if (step.name == "open") {
                // The known defect with Storm must not look like a scene.
                win32::Capture empty = image;
                for (std::size_t i = 0; i < empty.pixels.size(); ++i) empty.pixels[i] = image.pixels[i % 4];
                expect(different(image, empty) > 0.01, "the view shows the scene, not only its background");
            }
            if (step.name == "pick") {
                expect(app.workbench.selection().size() == 1 && app.workbench.selection()[0].HasPrefix(subject),
                       "a click in the middle selects what was framed");
                picked = app.workbench.selection()[0];
            }
            if (step.changes_view)
                expect(different(image, states.back().image) > 0.01, step.name + " changes the view");
            win32::save_image(image,
                              directory / ("person-" + std::to_string(states.size()) + "-" + step.name + ".png"));
            states.push_back(
                {comparable(read("session", {})), comparable(read("properties", {{"path", path}})), std::move(image)});
        }
        for (const auto& [operation, arguments] : observations)
            observed.push_back(comparable(read(operation, arguments)));
        prims = all_prims([&](const JsObject& query) { return read("prims", query); });
        expect_no_errors(app, "while a person works with the scene");
    }

    struct Reply {
        std::string tool;
        double ms;
        std::size_t bytes;
    };
    std::vector<Reply> replies;
    std::vector<double> differences;
    {
        const auto window = window_of("agent");
        auto& app = *window;
        AgentClient client(app);
        const auto call = [&](const std::string& tool, const JsObject& arguments = {}) {
            const auto start = std::chrono::steady_clock::now();
            const auto reply = client(tool, arguments);
            const auto took = std::chrono::steady_clock::now() - start;
            replies.push_back({tool, std::chrono::duration<double, std::milli>(took).count(), text(reply).size()});
            return reply;
        };
        const auto request = [&](const SceneStep& step) {
            return JsObject{{"command", JsValue(step.command)}, {"arguments", step.arguments()}};
        };
        const auto session = [&] { return comparable(call("observe_session")); };

        // Without permission nothing happens, whatever the kind of command.
        const auto before = view_of(app.workbench);
        const auto stage = app.workbench.stage();
        for (const auto& step : steps) {
            expect(told(call("command_run", request(step)), "outcome") == "refused",
                   step.name + " is refused without permission");
        }
        expect(told(call("observe_session"), "reason") == "not_permitted" && app.workbench.stage() == stage &&
                   app.workbench.selection().empty() && view_of(app.workbench) == before,
               "an agent without permission reads and changes nothing");
        for (const char* id : {"agent-reads", "agent-view-state-option-allow", "agent-edit-option-ask",
                               "agent-external-access-option-ask"}) {
            click(app, id);
            shows(app);
        }

        const auto decide = [&](const char* button) {
            std::this_thread::sleep_for(ui::AgentPanel::reading_time);
            shows(app);
            click(app, button);
            shows(app);
        };
        bool declined = false;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const auto& step = steps[i];
            const auto& expected = states[i];
            if (step.name == "select") {
                const auto found = call("observe_prims", {{"name", JsValue(name)}});
                expect(std::ranges::any_of(found.at("rows").GetJsArray(),
                                           [&](const JsValue& row) {
                                               return row.GetJsObject().at("asset").GetJsObject().at("path") == path;
                                           }),
                       "an agent finds the prim by its name");
            }
            if (step.name == "inspect") {
                const auto found = call("observe_properties", {{"path", path}});
                property = found.at("rows")
                               .GetJsArray()
                               .front()
                               .GetJsObject()
                               .at("asset")
                               .GetJsObject()
                               .at("name")
                               .GetString();
            }
            auto reply = call("command_run", request(step));
            if (told(reply, "outcome") == "waiting") {
                expect(session() == comparable(call("observe_session")), "a request that waits changes nothing");
                if (step.name == "unload" && !std::exchange(declined, true)) {
                    const auto revision = app.workbench.revision();
                    decide("agent-refuse");
                    reply = call("command_result", {{"request", reply.at("request")}});
                    expect(told(reply, "outcome") == "refused" && app.workbench.revision() == revision,
                           "what a person refuses does not run");
                    reply = call("command_run", request(step));
                }
                decide("agent-approve");
                reply = call("command_result", {{"request", reply.at("request")}});
            }
            expect(told(reply, "outcome") == (step.name == "missing variant" ? "refused" : "succeeded"),
                   step.name + " by an agent: " + text(reply));
            shows(app);
            const auto image = still_image(app);
            win32::save_image(image, directory / ("agent-" + std::to_string(i) + "-" + step.name + ".png"));
            const auto now = session();
            expect(now == expected.session, step.name + " leads to the same session.\nPerson: " +
                                                text(expected.session) + "\nAgent: " + text(now));
            expect(comparable(call("observe_properties", {{"path", path}})) == expected.properties,
                   step.name + " leads to the same properties");
            differences.push_back(different(image, expected.image));
            // Where two surfaces nearly coincide, a few pixels can show the other one.
            expect(differences.back() < 0.001, step.name + " leads to the same image, but " +
                                                   std::to_string(100 * differences.back()) + "% differ");
        }

        const auto readbacks = app.presenter.counters().capture_readbacks;
        for (std::size_t i = 0; i < observations.size(); ++i) {
            const auto& [operation, arguments] = observations[i];
            expect(comparable(call("observe_" + operation, arguments)) == observed[i],
                   "an agent reads the same " + operation);
        }
        expect(all_prims([&](const JsObject& query) { return call("observe_prims", query); }) == prims,
               "an agent reads the same prims");
        for (const char* tool : {"observe_presentation", "observe_diagnostics", "observe_hydra_scenes", "command_list"})
            expect(!call(tool).contains("reason"), std::string(tool) + " answers");
        expect(app.presenter.counters().capture_readbacks == readbacks, "observing reads nothing back");
        expect_no_errors(app, "while an agent works with the scene");
    }

    // Both gave the same commands, and the workbench judged them in the same way.
    struct Given {
        std::string command, arguments;
        workbench::Outcome outcome;
        std::vector<std::string> messages;
        bool operator==(const Given&) const = default;
    };
    const auto given = [&](const char* who, Source source) {
        std::vector<Given> result;
        std::size_t forbidden = 0, declined = 0;
        for (const auto& entry : automation::read_trace(directory / (std::string(who) + ".jsonl"))) {
            if (entry.request.source == Source::command_line) continue;
            expect(entry.request.source == source, "the trace names who gave a command");
            if (source == Source::agent && entry.permission == workbench::Permission::refuse) {
                ++forbidden;
                continue;
            }
            if (entry.permission == workbench::Permission::ask && !entry.request.approved) {
                ++declined;
                continue;
            }
            Given now{std::string(workbench::id(entry.request.command)),
                      text(automation::write_arguments(entry.request.command)),
                      entry.result.outcome,
                      {}};
            for (const auto& diagnostic : entry.result.diagnostics) now.messages.push_back(diagnostic.message);
            // A person's search follows each letter.
            if (now.command == "prims.search" && !result.empty() && result.back().command == now.command)
                result.back() = std::move(now);
            else
                result.push_back(std::move(now));
        }
        return std::tuple(result, forbidden, declined);
    };
    const auto [by_person, none, never] = given("person", Source::person);
    const auto [by_agent, forbidden, declined] = given("agent", Source::agent);
    expect(none == 0 && never == 0 && forbidden == steps.size() && declined == 1,
           "the trace has what an agent asked for in vain");
    expect(by_person.size() == steps.size() && by_person.size() == by_agent.size(), "each step is one command");
    for (std::size_t i = 0; i < steps.size(); ++i)
        expect(by_person[i] == by_agent[i], steps[i].name + " is the same command. Person: " + by_person[i].command +
                                                " " + by_person[i].arguments + ", agent: " + by_agent[i].command + " " +
                                                by_agent[i].arguments);

    std::ofstream file(directory / "replies.json");
    file << "{\n\"prims\": " << prims.size() << ",\n\"image_difference_percent\": [";
    for (std::size_t i = 0; i < differences.size(); ++i) file << (i ? ", " : "") << 100 * differences[i];
    file << "],\n\"replies\": [";
    for (std::size_t i = 0; i < replies.size(); ++i)
        file << (i ? ",\n" : "\n") << R"({"tool": ")" << replies[i].tool << R"(", "ms": )" << replies[i].ms
             << ", \"bytes\": " << replies[i].bytes << "}";
    file << "\n]\n}\n";
    if (!file) throw std::runtime_error("Cannot write the results");
    std::cout << "Scene test passed: " << steps.size() << " steps by a person and by an agent, " << prims.size()
              << " prims\n";
}

} // namespace kumiusd::native
