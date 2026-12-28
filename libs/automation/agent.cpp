#include <automation/agent.hpp>
#include <automation/command_text.hpp>
#include <automation/json_line.hpp>
#include <automation/json_values.hpp>
#include <automation/observation_text.hpp>
#include <algorithm>
#include <map>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::automation {

using inspection::Observed;
using inspection::Observer;
using inspection::Unavailable;

namespace {

JsObject error(const char* why, const std::string& reason) {
    return {{"error", JsObject{{"why", JsValue(why)}, {"reason", JsValue(reason)}}}};
}

template<class T> JsObject reply(const Observed<T>& observed) {
    if (!observed) return {{"error", write_unavailable(observed.unavailable())}};
    return {{"result", write_observation(*observed)}};
}

JsObject reply(const Result& result) {
    constexpr std::array outcomes{"succeeded", "failed", "refused"};
    return {{"result", JsObject{{"outcome", JsValue(outcomes.at(std::size_t(result.outcome)))},
                                {"revision", write(result.revision)},
                                {"diagnostics", write_diagnostics(result.diagnostics)}}}};
}

JsObject waits(std::uint64_t id) {
    return {{"result", JsObject{{"outcome", JsValue("waiting")}, {"request", write(id)}}}};
}

void read_nothing(const JsObject& arguments) {
    if (!arguments.empty()) fail("This operation takes no arguments");
}

std::uint64_t read_request(const JsObject& arguments) {
    std::uint64_t id = 0;
    read_members(arguments, "the operation", [&](auto&& visit) { visit("request", id); });
    return id;
}

template<class Rows>
using PageOf = Observed<inspection::Paged<Rows>> (Observer::*)(const SdfPath&, const inspection::Page&) const;
template<class Rows> JsObject observe(const Observer& observer, PageOf<Rows> of, const JsObject& arguments) {
    const auto [path, page] = read_page(arguments);
    return reply((observer.*of)(path, page));
}

using Observation = JsObject (*)(const Observer&, const JsObject&);
const std::map<std::string, Observation, std::less<>> observations{
    {"observe.session",
     [](const Observer& from, const JsObject& arguments) {
         read_nothing(arguments);
         return reply(from.session());
     }},
    {"observe.stage",
     [](const Observer& from, const JsObject& arguments) {
         read_nothing(arguments);
         return reply(from.stage());
     }},
    {"observe.presentation",
     [](const Observer& from, const JsObject& arguments) {
         read_nothing(arguments);
         return reply(from.presentation());
     }},
    {"observe.prims",
     [](const Observer& from, const JsObject& arguments) { return reply(from.prims(read_prim_query(arguments))); }},
    {"observe.properties",
     [](const Observer& from, const JsObject& arguments) { return observe(from, &Observer::properties, arguments); }},
    {"observe.value",
     [](const Observer& from, const JsObject& arguments) { return observe(from, &Observer::value, arguments); }},
    {"observe.metadata",
     [](const Observer& from, const JsObject& arguments) { return observe(from, &Observer::metadata, arguments); }},
    {"observe.layers",
     [](const Observer& from, const JsObject& arguments) { return observe(from, &Observer::layers, arguments); }},
    {"observe.composition",
     [](const Observer& from, const JsObject& arguments) { return observe(from, &Observer::composition, arguments); }},
    {"observe.hydra_scenes",
     [](const Observer& from, const JsObject& arguments) {
         read_nothing(arguments);
         return reply(from.hydra_scenes());
     }},
    {"observe.hydra_prims",
     [](const Observer& from, const JsObject& arguments) {
         return reply(from.hydra_prims(read_hydra_query(arguments)));
     }},
    {"observe.hydra_sources",
     [](const Observer& from, const JsObject& arguments) {
         return reply(from.hydra_sources(read_hydra_query(arguments)));
     }},
    {"observe.hydra_value",
     [](const Observer& from, const JsObject& arguments) {
         return reply(from.hydra_value(read_hydra_query(arguments)));
     }},
    {"observe.debug_flags",
     [](const Observer& from, const JsObject& arguments) {
         return reply(from.debug_flags(read_flag_query(arguments)));
     }},
    {"observe.diagnostics",
     [](const Observer& from, const JsObject& arguments) {
         const auto [after, count] = read_messages_query(arguments);
         const auto diagnostics = from.diagnostics(after, count);
         if (!diagnostics) return JsObject{{"error", write_unavailable(diagnostics.unavailable())}};
         return JsObject{{"result", write_observation(*diagnostics, count)}};
     }},
};

// Spells out what a text can use to look like another one: controls, characters without a shape, and those that change
// the direction of others.
std::string readable(const std::string& text) {
    std::ostringstream result;
    for (const auto character : TfUtf8CodePointView(text)) {
        const auto code = character.AsUInt32();
        const auto among = [&](std::uint32_t first, std::uint32_t last) { return code >= first && code <= last; };
        if (among(0, 0x1f) || among(0x7f, 0xa0) || code == 0xad || code == 0x34f || code == 0x61c ||
            among(0x115f, 0x1160) || among(0x17b4, 0x17b5) || among(0x180b, 0x180f) || among(0x2000, 0x200f) ||
            among(0x2028, 0x202f) || among(0x205f, 0x206f) || code == 0x3000 || code == 0x3164 ||
            among(0xfe00, 0xfe0f) || code == 0xfeff || code == 0xffa0 || among(0xfff0, 0xfffd) ||
            among(0xe0000, 0xe0fff))
            result << "\\u{" << std::hex << code << "}";
        else
            result << character;
    }
    return result.str();
}

JsObject list_commands(Permissions permissions) {
    constexpr std::array kinds{"view_state", "edit", "external_access"};
    constexpr std::array names{"refuse", "ask", "allow"};
    JsArray commands;
    for (const auto& [id, kind, arguments] : describe_commands())
        commands.push_back(JsObject{{"command", JsValue(std::string(id))},
                                    {"kind", JsValue(kinds.at(std::size_t(kind)))},
                                    {"permission", JsValue(names.at(std::size_t(permissions.of(kind))))},
                                    {"arguments", arguments}});
    return {{"result", JsObject{{"commands", commands}}}};
}

} // namespace

Agent::Agent(Workbench& workbench, const Observer& observer) : workbench_(workbench), observer_(observer) {}

Agent::~Agent() {
    shower_ = {}; // The application is going away too.
    while (!waiting_.empty()) decide(waiting_.front().id, false);
}

JsObject Agent::call(const std::string& operation, const JsObject& arguments) {
    JsObject result;
    try {
        result = answer(operation, arguments);
    } catch (const std::runtime_error& problem) {
        result = error("invalid", problem.what());
    }
    if (listener_) listener_(operation, arguments, result);
    return result;
}

Result Agent::execute(const Request& request) {
    auto result = workbench_.execute(request);
    if (shower_) shower_(request.command, result);
    return result;
}

JsObject Agent::answer(const std::string& operation, const JsObject& arguments) {
    if (const auto found = observations.find(operation); found != observations.end()) {
        if (!workbench_.permissions().read) return error("not_permitted", "The application does not let agents read");
        return found->second(observer_, arguments);
    }
    if (operation == "command.list") {
        read_nothing(arguments);
        return list_commands(workbench_.permissions());
    }
    if (operation == "command.run") return run(arguments);
    if (operation == "command.result" || operation == "command.withdraw") {
        const auto id = read_request(arguments);
        if (const auto found = find(id); found != waiting_.end())
            return operation == "command.result" ? waits(id) : reply(decide(id, false));
        for (const auto& [request, result] : decided_)
            if (request == id) return reply(result);
        return error("missing", "No request with this number is waiting or was decided lately");
    }
    return error("unknown_operation", "There is no operation with this name");
}

JsObject Agent::run(const JsObject& arguments) {
    std::string id;
    JsObject of_command;
    std::optional<Revision> revision;
    for (const auto& [name, value] : arguments) {
        if (name == "command")
            read(value, id);
        else if (name == "arguments")
            of_command = object(value);
        else if (name == "based_on")
            read(value, revision);
        else
            fail("command.run has an argument that it does not know");
    }
    Request request{read_command(id, of_command), revision, Source::agent};
    auto permissions = workbench_.permissions();
    if (permissions.of(kind(request.command)) != Permission::ask) return reply(execute(request));
    if (waiting_.size() == waiting_limit)
        return error("busy", "Too many requests wait for a person to decide. Try again after one of them has");
    if (!request.revision) {
        workbench_.settle();
        request.revision = workbench_.revision();
    }
    auto shown = readable(write_line(write_arguments(request.command)));
    if (shown.size() > readable_limit) fail("The arguments are too long for a person to decide about them");
    waiting_.push_back({++last_, std::move(request), std::move(shown)});
    return waits(last_);
}

std::deque<Agent::Waiting>::iterator Agent::find(std::uint64_t id) {
    return std::ranges::find(waiting_, id, &Waiting::id);
}

Result Agent::decide(std::uint64_t id, bool approved) {
    const auto found = find(id);
    if (found == waiting_.end()) throw std::logic_error("This request does not wait");
    auto request = std::move(found->request);
    waiting_.erase(found);
    request.approved = approved;
    // A refusal goes there too, so that it is recorded. If agents may do this by now, it must still not run.
    const auto own = workbench_.permissions();
    if (!approved) {
        auto asking = own;
        asking.of(kind(request.command)) = Permission::ask;
        workbench_.grant(asking);
    }
    auto result = execute(request);
    workbench_.grant(own);
    decided_.emplace_back(id, result);
    if (decided_.size() > kept_results) decided_.pop_front();
    return result;
}

} // namespace kumiusd::automation
