// Works with a session as an MCP client does, through Kumihimo's server and the program that a client starts.
#include "../workbench/fake_renderer.hpp"
#include <agent/connection.hpp>
#include <automation/agent.hpp>
#include <automation/json_line.hpp>
#include <kumihimo/agent_rpc/mcp.hpp>
#include <kumihimo/default_fonts/font_roles.hpp>
#include <kumihimo/fonts_builtin/builtin_font_shaper.hpp>
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <set>
#include <source_location>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd;
using automation::read_line;
using automation::write_line;
using workbench::Permission;
namespace authoring = kumihimo::authoring;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}
template<class T> T take(kumihimo::Result<T> result) {
    if (!result) throw std::runtime_error(result.diagnostics.front().message);
    return std::move(*result.value);
}

JsObject member(const JsObject& object, const char* name) { return object.at(name).GetJsObject(); }
std::string text(const JsObject& object, const char* name) { return object.at(name).GetString(); }

std::string unique_name() {
    static int count = 0;
    return "test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++count);
}

// An application with a stage, and a UI with a button that approves.
struct Application {
    explicit Application(const std::string& fixture) {
        workbench.use(&renderer);
        check(workbench.execute({workbench::OpenStage{fixture}}).outcome == workbench::Outcome::succeeded);
        workbench.camera();
        take(kumihimo::default_fonts::register_default_fonts(fonts));
        runtime.emplace(authoring::RuntimeOptions{.viewport = {200, 100}, .text = &fonts, .composes_from_state = true});
        const auto approve = take(runtime->command(
            authoring::Command("test.approve", "Approve").run([this](authoring::Change&) { approved = true; })));
        auto view = take(authoring::Runtime::load_view(
            R"(view Main { command test.approve  Button { id: "approve"  label: "Approve"  on activate: test.approve } })",
            "test.kumihimo"));
        view.command("test.approve", approve);
        take(runtime->mount(view));
    }
    void listen() {
        connection.emplace(*runtime, agent, name, [] {});
    }
    // Answers until something is done, as the application's loop does.
    template<class T> T serve_until(std::future<T> done) {
        while (done.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
            if (connection) connection->answer();
        return done.get();
    }

    FakeRenderer renderer;
    workbench::Workbench workbench;
    inspection::DiagnosticLog log;
    inspection::Observer observer{workbench, log};
    automation::Agent agent{workbench, observer};
    kumihimo::BuiltinFontShaper fonts;
    std::optional<authoring::Runtime> runtime;
    bool approved = false;
    std::string name = unique_name();
    std::optional<agent::Connection> connection;
};

const JsObject modern_meta{
    {"io.modelcontextprotocol/protocolVersion", JsValue(std::string(kumihimo::agent_rpc::mcp::protocol_version))},
    {"io.modelcontextprotocol/clientCapabilities", JsObject{}}};

JsObject message(const char* method, JsObject params = {}, bool modern = true) {
    if (modern) params["_meta"] = modern_meta;
    return {{"jsonrpc", JsValue("2.0")}, {"id", JsValue(7)}, {"method", JsValue(method)}, {"params", params}};
}
JsObject tool_call(const std::string& name, JsObject arguments = {}, bool modern = true) {
    return message("tools/call", {{"name", JsValue(name)}, {"arguments", std::move(arguments)}}, modern);
}

// One message through what the program does, in this process.
std::string relay(const std::string& name, const JsObject& request) {
    std::istringstream in(write_line(request) + '\n');
    std::ostringstream out;
    check(kumihimo::agent_rpc::mcp::relay(agent::address(name), in, out).empty());
    return out.str();
}
JsObject ask(Application& app, const JsObject& request) {
    const auto answer = read_line(
        app.serve_until(std::async(std::launch::async, [name = app.name, request] { return relay(name, request); })));
    check(answer.at("id").GetInt64() == 7);
    return answer;
}
JsObject call(Application& app, const std::string& tool, JsObject arguments = {}) {
    return member(ask(app, tool_call(tool, std::move(arguments))), "result");
}
bool failed(const JsObject& result) { return result.at("isError").GetBool(); }
JsObject content(const JsObject& result) { return member(result, "structuredContent"); }

// The tools take what their schemas say, and what an agent does through them is what it may do.
void offers_the_operations(const std::string& fixture) {
    Application app(fixture);
    app.listen();
    auto refused = call(app, "observe_session");
    check(failed(refused) && text(content(refused), "reason") == "not_permitted");
    refused =
        call(app, "command_run", {{"command", JsValue("time.set")}, {"arguments", JsObject{{"time", JsValue(5)}}}});
    check(failed(refused) && text(content(refused), "outcome") == "refused" && content(refused).contains("revision") &&
          app.workbench.time() != 5);

    app.workbench.grant({.read = true, .view_state = Permission::allow, .edit = Permission::ask});
    std::set<std::string> names;
    const auto listed = member(ask(app, message("tools/list")), "result");
    for (const auto& each : listed.at("tools").GetJsArray()) {
        const auto& tool = each.GetJsObject();
        const auto name = text(tool, "name");
        check(names.insert(name).second && !text(tool, "title").empty());
        check(member(tool, "annotations").at("readOnlyHint").GetBool() ==
              (name != "command_run" && name != "command_withdraw"));
        JsObject arguments;
        for (const auto& [argument, schema] : member(member(tool, "inputSchema"), "properties")) {
            const auto type = text(schema.GetJsObject(), "type");
            arguments[argument] = type == "string"    ? JsValue(argument == "command" ? "time.step" : "/World/Object")
                                  : type == "boolean" ? JsValue(true)
                                  : type == "object"  ? JsValue(JsObject{})
                                  : type == "array"   ? JsValue(JsArray{JsValue("xform")})
                                                      : JsValue(1);
        }
        const auto result = call(app, name, arguments);
        // It may find nothing or refuse, but it understood every argument.
        check(!failed(result) || text(content(result), "reason") != "invalid" ||
              write_line(content(result)).find("argument") == std::string::npos);
    }
    check(names.size() == 19);

    check(!failed(call(app, "observe_prims")));
    // A client that shows a model only text gives it the same.
    const auto value = call(app, "observe_value", {{"path", JsValue("/World/Object.points")}});
    const auto items = value.at("content").GetJsArray();
    check(!failed(value) && items.size() == 1 && read_line(text(items[0].GetJsObject(), "text")) == content(value));
    // Whole numbers and others arrive as they were.
    for (const double time : {5., 6.5}) {
        const auto ran = call(app, "command_run",
                              {{"command", JsValue("time.set")}, {"arguments", JsObject{{"time", JsValue(time)}}}});
        check(!failed(ran) && text(content(ran), "outcome") == "succeeded" && app.workbench.time() == time);
    }
    const auto unknown = call(app, "observe_session", {{"all", JsValue(true)}});
    check(failed(unknown) && text(content(unknown), "reason") == "invalid");
    const auto waits = call(app, "command_run", {{"command", JsValue("variant.set")}});
    check(!failed(waits) && text(content(waits), "outcome") == "waiting" && app.agent.waiting().size() == 1);
    // What a person refuses did not succeed, but a request that is withdrawn did what was asked.
    const JsObject first{{"request", content(waits).at("request")}};
    check(!failed(call(app, "command_result", first)));
    app.agent.decide(app.agent.waiting().front().id, false);
    const auto declined = call(app, "command_result", first);
    check(failed(declined) && text(content(declined), "outcome") == "refused");
    const auto again = call(app, "command_run", {{"command", JsValue("variant.set")}});
    const auto withdrawn = call(app, "command_withdraw", {{"request", content(again).at("request")}});
    check(!failed(withdrawn) && text(content(withdrawn), "outcome") == "refused" && app.agent.waiting().empty());
}

// An agent that could press Approve would need no person, and one that could read the UI no permission to read.
void hides_the_interface(const std::string& fixture) {
    Application app(fixture);
    app.listen();
    app.workbench.grant({.read = true,
                         .view_state = Permission::allow,
                         .edit = Permission::allow,
                         .external_access = Permission::allow});
    check(content(call(app, "ui_query")).at("nodes").GetJsArray().empty());
    check(write_line(content(call(app, "ui_schema"))).find("pprove") == std::string::npos);
    const JsObject target{{"id", JsValue("approve")}};
    check(failed(call(app, "ui_act", {{"command", JsValue("test.approve")}})));
    check(failed(call(app, "ui_act", {{"target", target}, {"action", JsValue("activate")}})));
    // The program does not stay for the answer to a wait alone, but answers come in order.
    std::istringstream waited(app.serve_until(std::async(std::launch::async, [&] {
        std::istringstream in(write_line(tool_call("ui_wait", {{"query", target}, {"timeout_ms", JsValue(60000)}})) +
                              '\n' + write_line(tool_call("observe_stage")) + '\n');
        std::ostringstream out;
        check(kumihimo::agent_rpc::mcp::relay(agent::address(app.name), in, out).empty());
        return out.str();
    })));
    std::string line;
    check(std::getline(waited, line) && text(content(member(read_line(line), "result")), "reason") == "busy");
    check(std::getline(waited, line) && !failed(member(read_line(line), "result")));
    check(failed(call(app, "ui_capture")));
    const auto verified =
        call(app, "ui_verify",
             {{"invariants",
               JsArray{JsObject{{"name", JsValue("there")}, {"check", JsValue("visible")}, {"target", target}}}}});
    const auto results = content(verified).at("results").GetJsArray();
    check(results.size() == 1 && text(results[0].GetJsObject(), "status") != "passed");
    check(!app.approved);
}

void connects(const std::string& fixture) {
    Application app(fixture);
    app.workbench.grant({.read = true, .view_state = Permission::allow});
    check(agent::valid_name("default") && !agent::valid_name("") && !agent::valid_name("no name") &&
          !agent::valid_name(std::string(64, 'a')));
    check(text(content(call(app, "observe_stage")), "reason") == "not_running");
    app.listen();
    bool taken = false;
    try {
        agent::Connection(*app.runtime, app.agent, app.name, [] {});
    } catch (const std::runtime_error&) {
        taken = true;
    }
    check(taken);

    // Several clients at a time, each with an answer of its own.
    app.serve_until(std::async(std::launch::async, [&] {
        std::vector<std::future<std::string>> clients;
        for (int i = 0; i < 4; ++i)
            clients.push_back(std::async(std::launch::async, [&, i] {
                return relay(app.name, tool_call("observe_prims", {{"count", JsValue(i + 1)}}));
            }));
        for (auto& client : clients) check(!failed(member(read_line(client.get()), "result")));
    }));

    // What waits when a person ends the connection does not run, not even with the next one.
    const auto time = app.workbench.time();
    auto left = std::async(std::launch::async, [&] {
        return relay(app.name, tool_call("command_run", {{"command", JsValue("time.set")},
                                                         {"arguments", JsObject{{"time", JsValue(time + 1)}}}}));
    });
    check(left.wait_for(std::chrono::milliseconds(300)) == std::future_status::timeout);
    app.connection.reset();
    check(failed(member(read_line(left.get()), "result")));
    app.listen();
    check(!failed(call(app, "observe_stage")) && app.workbench.time() == time);
}

// A client that listed no tools, because there was no window, learns of them without a call when one opens.
void tells_a_client_that_began_first(Application& app, const std::filesystem::path& program,
                                     const std::filesystem::path& output, const JsObject& initialized) {
    const std::unique_ptr<FILE, decltype(&_pclose)> input(
        _wpopen((L"\"\"" + program.wstring() + L"\" " + std::wstring(app.name.begin(), app.name.end()) + L" > \"" +
                 output.wstring() + L"\"\"")
                    .c_str(),
                L"wb"),
        &_pclose);
    check(input != nullptr);
    const auto send = [&](const JsObject& each) {
        const auto line = write_line(each) + '\n';
        check(std::fwrite(line.data(), 1, line.size(), input.get()) == line.size() && std::fflush(input.get()) == 0);
    };
    // The next line that the program wrote. The window answers meanwhile, if it is open.
    std::size_t taken = 0;
    const auto next = [&] {
        for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
             std::chrono::steady_clock::now() < until; std::this_thread::sleep_for(std::chrono::milliseconds(5))) {
            if (app.connection) app.connection->answer();
            std::ifstream file(output, std::ios::binary);
            const std::string all{std::istreambuf_iterator<char>(file), {}};
            if (const auto end = all.find('\n', taken); end != std::string::npos) {
                const auto begin = std::exchange(taken, end + 1);
                return read_line(all.substr(begin, end - begin));
            }
        }
        throw std::runtime_error("The program wrote no further line");
    };
    send(message("initialize", {{"protocolVersion", JsValue("2025-11-25")}}, false));
    check(next().contains("result"));
    send(initialized);
    send(message("tools/list", {}, false));
    check(member(next(), "result").at("tools").GetJsArray().empty());
    app.listen();
    check(text(next(), "method") == "notifications/tools/list_changed");
    send(message("tools/list", {}, false));
    check(member(next(), "result").at("tools").GetJsArray().size() == 19);
}

// As a client does it: starts the program, writes lines to it and reads lines.
void serves_a_client(const std::string& fixture, const std::filesystem::path& program) {
    Application app(fixture);
    app.workbench.grant({.read = true, .view_state = Permission::allow});
    const auto directory = std::filesystem::temp_directory_path() / ("kumi-usd-" + app.name);
    std::filesystem::create_directory(directory);
    const auto run = [&](const std::vector<JsObject>& messages) {
        {
            std::ofstream input(directory / "in", std::ios::binary);
            for (const auto& each : messages) input << write_line(each) << "\r\n";
        }
        const auto status = app.serve_until(std::async(std::launch::async, [&] {
            const auto quoted = [](const std::filesystem::path& path) { return L"\"" + path.wstring() + L"\""; };
            return _wsystem((L"\"" + quoted(program) + L" " + std::wstring(app.name.begin(), app.name.end()) + L" < " +
                             quoted(directory / "in") + L" > " + quoted(directory / "out") + L"\"")
                                .c_str());
        }));
        check(status == 0);
        std::vector<JsObject> answers;
        std::ifstream output(directory / "out", std::ios::binary);
        for (std::string line; std::getline(output, line);) answers.push_back(read_line(line));
        return answers;
    };
    // Without the application, the program still answers.
    const auto alone = run({message("server/discover"), tool_call("observe_stage"), message("tools/list")});
    check(alone.size() == 3 &&
          text(member(alone[0], "result"), "instructions").find("Let Agents Connect") != std::string::npos);
    check(text(content(member(alone[1], "result")), "reason") == "not_running");
    check(member(alone[2], "result").at("tools").GetJsArray().empty());

    const JsObject initialized{{"jsonrpc", JsValue("2.0")}, {"method", JsValue("notifications/initialized")}};
    tells_a_client_that_began_first(app, program, directory / "late", initialized);
    const auto answers =
        run({message("initialize", {{"protocolVersion", JsValue("2025-11-25")}}, false), initialized,
             message("tools/list", {}, false), tool_call("observe_stage", {}, false),
             tool_call("command_run", {{"command", JsValue("time.set")}, {"arguments", JsObject{{"time", JsValue(9)}}}},
                       false),
             tool_call("observe_session", {}, false)});
    check(answers.size() == 5 && app.workbench.time() == 9);
    const auto listed = write_line(answers[1]);
    check(listed.find("\"observe_stage\"") != std::string::npos && listed.find("\"ui_query\"") == std::string::npos);
    check(content(member(answers[4], "result")).at("time").GetInt64() == 9);
    std::filesystem::remove_all(directory);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Usage: agent_test <tests/fixtures/flat_shapes.usda> <kumi-usd-mcp>");
        offers_the_operations(argv[1]);
        hides_the_interface(argv[1]);
        connects(argv[1]);
        serves_a_client(argv[1], argv[2]);
        std::cout << "Agent test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
