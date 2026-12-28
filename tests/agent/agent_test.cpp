// Speaks MCP with a session, by itself and through the pipe and the program that a client starts.
#include "../workbench/fake_renderer.hpp"
#include <agent/mcp.hpp>
#include <agent/pipe.hpp>
#include <automation/agent.hpp>
#include <automation/json_line.hpp>
#include <windows.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <set>
#include <source_location>
#include <stdexcept>
#include <thread>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd;
using automation::read_line;
using automation::write_line;
using workbench::Permission;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}

JsObject member(const JsObject& object, const char* name) { return object.at(name).GetJsObject(); }
std::string text(const JsObject& object, const char* name) { return object.at(name).GetString(); }

struct Session {
    explicit Session(const std::string& fixture) {
        workbench.use(&renderer);
        check(workbench.execute({workbench::OpenStage{fixture}}).outcome == workbench::Outcome::succeeded);
        workbench.camera();
    }
    FakeRenderer renderer;
    workbench::Workbench workbench;
    inspection::DiagnosticLog log;
    inspection::Observer observer{workbench, log};
    automation::Agent agent{workbench, observer};
};

const JsObject modern_meta{{"io.modelcontextprotocol/protocolVersion", JsValue("2026-07-28")},
                           {"io.modelcontextprotocol/clientCapabilities", JsObject{}}};

JsObject message(const char* method, JsObject params = {}, bool modern = true) {
    if (modern) params["_meta"] = modern_meta;
    return {{"jsonrpc", JsValue("2.0")}, {"id", JsValue(7)}, {"method", JsValue(method)}, {"params", params}};
}
JsObject tool_call(const char* name, JsObject arguments = {}) {
    return message("tools/call", {{"name", JsValue(name)}, {"arguments", std::move(arguments)}});
}

JsObject ask(agent::McpServer& server, const JsObject& request) {
    const auto line = server.answer(write_line(request));
    check(line && line->find('\n') == std::string::npos);
    auto answer = read_line(*line);
    check(text(answer, "jsonrpc") == "2.0" && answer.at("id") == JsValue(std::uint64_t(7)));
    return answer;
}
int code_of(const JsObject& answer) { return int(member(answer, "error").at("code").GetInt64()); }

void speaks_the_protocol() {
    std::vector<std::string> called;
    const agent::McpServer::Call call = [&](const std::string& operation, const JsObject&) {
        called.push_back(operation);
        if (operation == "observe.stage") return JsObject{{"error", JsObject{{"why", JsValue("missing")}}}};
        if (operation == "command.run") return JsObject{{"result", JsObject{{"outcome", JsValue("refused")}}}};
        return JsObject{{"result", JsObject{{"text", JsValue("a\nb \xe5\xa0\xb4")}}}};
    };
    agent::McpServer server(call);
    // Without a handshake.
    const auto discovered = member(ask(server, message("server/discover")), "result");
    check(text(discovered, "resultType") == "complete" && discovered.contains("ttlMs") &&
          text(discovered, "cacheScope") == "private" && member(discovered, "capabilities").contains("tools") &&
          discovered.at("supportedVersions").GetJsArray() == JsArray{JsValue("2026-07-28")} &&
          member(discovered, "_meta").contains("io.modelcontextprotocol/serverInfo"));
    const auto listed = member(ask(server, message("tools/list")), "result");
    std::set<std::string> names;
    for (const auto& each : listed.at("tools").GetJsArray()) {
        const auto& tool = each.GetJsObject();
        const auto name = text(tool, "name");
        check(name.size() <= 64 && name.find_first_not_of("abcdefghijklmnopqrstuvwxyz_") == std::string::npos);
        check(names.insert(name).second && text(member(tool, "inputSchema"), "type") == "object");
        check(member(tool, "annotations").at("readOnlyHint").GetBool() ==
              (name != "command_run" && name != "command_withdraw"));
    }
    check(names.size() == 14);

    const auto good = member(ask(server, tool_call("observe_session")), "result");
    check(!good.at("isError").GetBool() && text(member(good, "structuredContent"), "text") == "a\nb \xe5\xa0\xb4");
    const auto content = good.at("content").GetJsArray();
    check(content.size() == 1 &&
          read_line(text(content[0].GetJsObject(), "text")) == member(good, "structuredContent"));
    check(member(ask(server, tool_call("observe_stage")), "result").at("isError").GetBool());
    check(member(ask(server, tool_call("command_run")), "result").at("isError").GetBool());
    check(called == std::vector<std::string>{"observe.session", "observe.stage", "command.run"});

    check(code_of(ask(server, tool_call("observe.session"))) == -32602);
    check(code_of(ask(server, message("resources/list"))) == -32601);
    check(code_of(ask(server, message("tools/list", {}, false))) == -32602); // Neither a version nor a handshake.
    auto newer = message("tools/list");
    newer["params"] = JsObject{{"_meta", JsObject{{"io.modelcontextprotocol/protocolVersion", JsValue("2099-01-01")},
                                                  {"io.modelcontextprotocol/clientCapabilities", JsObject{}}}}};
    const auto unsupported = ask(server, newer);
    check(code_of(unsupported) == -32022 && member(member(unsupported, "error"), "data").contains("supported"));
    auto incomplete = message("tools/list");
    incomplete["params"] =
        JsObject{{"_meta", JsObject{{"io.modelcontextprotocol/protocolVersion", JsValue("2026-07-28")}}}};
    check(code_of(ask(server, incomplete)) == -32602);

    // With one, as older clients.
    agent::McpServer older(call);
    for (const auto& [wanted, given] : {std::pair("2025-06-18", "2025-06-18"), std::pair("2024-11-05", "2025-11-25")}) {
        const auto begun =
            member(ask(older, message("initialize", {{"protocolVersion", JsValue(wanted)}}, false)), "result");
        check(text(begun, "protocolVersion") == given && begun.contains("serverInfo") && !begun.contains("resultType"));
    }
    check(!older.answer(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"));
    check(member(ask(older, message("tools/list", {}, false)), "result").size() == 1);
    check(member(ask(older, message("ping", {}, false)), "result").empty());

    // What is no request gets an error, and nothing worse.
    const auto code = [&](const std::string& line) { return code_of(read_line(*server.answer(line))); };
    check(code("hello") == -32700 && code("[]") == -32700 && code(std::string(1'000'000, '[')) == -32700);
    check(code(R"({"jsonrpc":"2.0","id":null,"method":"ping"})") == -32600);
    check(code(R"({"jsonrpc":"2.0","id":1})") == -32600);
    check(code(R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":[]})") == -32602);
}

// The tools take what their schemas say, and what an agent does through them is what it may do.
void offers_the_operations(const std::string& fixture) {
    Session session(fixture);
    agent::McpServer server([&](const std::string& operation, const JsObject& arguments) {
        return session.agent.call(operation, arguments);
    });
    const auto call = [&](const char* tool, JsObject arguments = {}) {
        return member(ask(server, tool_call(tool, std::move(arguments))), "result");
    };
    check(call("observe_session").at("isError").GetBool());
    session.workbench.grant({.read = true, .view_state = Permission::allow, .edit = Permission::ask});
    const auto listed = member(ask(server, message("tools/list")), "result");
    for (const auto& each : listed.at("tools").GetJsArray()) {
        const auto& tool = each.GetJsObject();
        JsObject arguments;
        for (const auto& [name, schema] : member(member(tool, "inputSchema"), "properties")) {
            const auto type = text(schema.GetJsObject(), "type");
            arguments[name] = type == "string"    ? JsValue(name == "command" ? "time.step" : "/World/Object")
                              : type == "boolean" ? JsValue(true)
                              : type == "object"  ? JsValue(JsObject{})
                                                  : JsValue(1);
        }
        const auto content = member(call(text(tool, "name").c_str(), arguments), "structuredContent");
        // It may find nothing or refuse, but it understood every argument.
        check(!content.contains("why") || text(content, "why") != "invalid" ||
              text(content, "reason").find("argument") == std::string::npos);
    }
    check(!call("observe_prims").at("isError").GetBool());
    check(!call("observe_value", {{"path", JsValue("/World/Object.points")}}).at("isError").GetBool());
    check(!call("command_run", {{"command", JsValue("time.set")}, {"arguments", JsObject{{"time", JsValue(5)}}}})
               .at("isError")
               .GetBool() &&
          session.workbench.time() == 5);
    const auto waits = call("command_run", {{"command", JsValue("variant.set")}});
    check(!waits.at("isError").GetBool() && text(member(waits, "structuredContent"), "outcome") == "waiting");
}

std::string unique_name() {
    static int count = 0;
    return "test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++count);
}

void connects() {
    using Status = agent::Reply::Status;
    const auto name = unique_name();
    check(agent::ask(name, "a").status == Status::not_running &&
          agent::ask("no name", "a").status == Status::not_running);
    std::atomic<int> woken = 0;
    std::optional<agent::PipeServer> server;
    server.emplace(name, [&] { ++woken; });
    bool taken = false;
    try {
        agent::PipeServer(name, [] {});
    } catch (const std::runtime_error&) {
        taken = true;
    }
    check(taken);

    // Several clients at a time, each with an answer of its own, also one that fills the pipe many times.
    std::vector<std::thread> clients;
    std::atomic<int> right = 0;
    for (int i = 0; i < 8; ++i)
        clients.emplace_back([&, i] {
            const std::string line(i == 0 ? 900'000 : 10, char('a' + i));
            const auto reply = agent::ask(name, line);
            if (reply.status == Status::answered && reply.line == line + line + line) ++right;
        });
    for (int answered = 0; answered < 8;) {
        if (const auto line = server->take()) {
            server->answer(*line + *line + *line);
            ++answered;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    for (auto& client : clients) client.join();
    check(right == 8 && woken == 8);

    // A request that is too long reaches nobody, and the next one is served.
    check(agent::ask(name, std::string(agent::request_limit + 1, 'a')).status == Status::lost && woken == 8);
    // The application can go away while a client waits, and come back.
    std::thread waiting([&] { right = agent::ask(name, "b").status == Status::lost ? 1 : 0; });
    while (woken < 9) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    server.reset();
    waiting.join();
    check(right == 1 && agent::ask(name, "c").status == Status::not_running);
    server.emplace(name, [] {});
}

// As a client does it: starts the program, writes lines to it and reads lines.
void serves_a_client(const std::string& fixture, const std::filesystem::path& program) {
    Session session(fixture);
    session.workbench.grant({.read = true, .view_state = Permission::allow});
    const auto name = unique_name();
    const auto directory = std::filesystem::temp_directory_path() / ("kumi-usd-" + name);
    std::filesystem::create_directory(directory);
    const auto run = [&](const std::vector<JsObject>& messages, bool listens) {
        {
            std::ofstream input(directory / "in", std::ios::binary);
            for (const auto& each : messages) input << write_line(each) << "\r\n";
        }
        std::atomic<int> status = -1;
        std::optional<agent::PipeServer> server;
        if (listens) server.emplace(name, [] {});
        std::thread client([&] {
            const auto quoted = [](const std::filesystem::path& path) { return L"\"" + path.wstring() + L"\""; };
            status = _wsystem((L"\"" + quoted(program) + L" " + std::wstring(name.begin(), name.end()) + L" < " +
                               quoted(directory / "in") + L" > " + quoted(directory / "out") + L"\"")
                                  .c_str());
        });
        while (status == -1) {
            if (server)
                if (const auto line = server->take()) server->answer(session.agent.call(*line));
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        client.join();
        check(status == 0);
        std::vector<JsObject> answers;
        std::ifstream output(directory / "out", std::ios::binary);
        for (std::string line; std::getline(output, line);) answers.push_back(read_line(line));
        return answers;
    };
    const JsObject initialized{{"jsonrpc", JsValue("2.0")}, {"method", JsValue("notifications/initialized")}};
    const auto answers = run(
        {message("initialize", {{"protocolVersion", JsValue("2025-11-25")}}, false), initialized,
         message("tools/list", {}, false), tool_call("observe_stage"),
         tool_call("command_run", {{"command", JsValue("time.set")}, {"arguments", JsObject{{"time", JsValue(9)}}}}),
         tool_call("observe_session")},
        true);
    check(answers.size() == 5 && session.workbench.time() == 9);
    check(member(member(answers[4], "result"), "structuredContent").at("time").GetReal() == 9);
    // Without the application, the program still answers and says what to do.
    const auto alone = run({message("tools/list"), tool_call("observe_stage")}, false);
    check(alone.size() == 2 && alone[0].contains("result"));
    const auto told = member(alone[1], "result");
    check(told.at("isError").GetBool() && text(member(told, "structuredContent"), "why") == "not_running");
    std::filesystem::remove_all(directory);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Usage: agent_test <tests/fixtures/flat_shapes.usda> <kumi-usd-mcp>");
        speaks_the_protocol();
        offers_the_operations(argv[1]);
        connects();
        serves_a_client(argv[1], argv[2]);
        std::cout << "Agent test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
