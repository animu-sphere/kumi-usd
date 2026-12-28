// kumi-usd-mcp: what an MCP client starts to work with a window of KumiUSD that is open, or that opens later.
#include <agent/mcp.hpp>
#include <agent/pipe.hpp>
#include <automation/json_line.hpp>
#include <fcntl.h>
#include <io.h>
#include <cstdio>
#include <iostream>
#include <string>

using namespace kumiusd;
using pxr::JsObject, pxr::JsValue;

int main(int argc, char** argv) {
    const std::string name = argc > 1 ? argv[1] : "default";
    if (argc > 2 || !agent::valid_name(name) || name.starts_with("-")) {
        std::cerr << "Usage: kumi-usd-mcp [<name>]\n\n"
                     "Serves the Model Context Protocol on standard input and output, for the window of kumi-usd that\n"
                     "listens at this name: \"default\", or as given to kumi-usd --agent.\n";
        return 2;
    }
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    agent::McpServer server([&](const std::string& operation, const JsObject& arguments) {
        const auto error = [](const char* why, const char* reason) {
            return JsObject{{"error", JsObject{{"why", JsValue(why)}, {"reason", JsValue(reason)}}}};
        };
        const auto line = automation::write_line(JsObject{{"operation", JsValue(operation)}, {"arguments", arguments}});
        if (line.size() > agent::request_limit) return error("invalid", "The arguments are too long");
        const auto reply = agent::ask(name, line);
        switch (reply.status) {
            case agent::Reply::Status::answered:
                return automation::read_line(reply.line);
            case agent::Reply::Status::busy:
                return error("busy", "KumiUSD is serving others. Try again");
            case agent::Reply::Status::lost:
                return error("connection_lost",
                             "KumiUSD ended the connection. A command may have run, so observe before trying again");
            default:
                return error("not_running",
                             "No window of KumiUSD lets agents connect at this name. A person has to open "
                             "one and choose Agent > Let Agents Connect");
        }
    });
    for (std::string line; std::getline(std::cin, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (const auto answer = server.answer(line)) std::cout << *answer << '\n' << std::flush;
    }
}
