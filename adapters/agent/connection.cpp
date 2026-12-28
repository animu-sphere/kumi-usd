#include <agent/connection.hpp>
#include <kumihimo/ui/document.hpp>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::agent {

using kumihimo::JsonValue;

namespace {

struct Entry {
    const char *operation, *title, *description;
    const char* properties; // Of the input, as the members of a JSON object.
    const char* required;   // Names, as the items of a JSON array.
    bool reads = true;
};

constexpr const char* no_properties = "";
constexpr const char* page = R"(
    "path": {"type": "string", "description": "The object's path, such as /World/Object or /World/Object.points."},
    "first": {"type": "integer", "minimum": 0, "description": "The first row. From 1 on, pass revision and time too."},
    "count": {"type": "integer", "minimum": 1, "maximum": 1000, "default": 100},
    "revision": {"type": "integer", "minimum": 0, "description": "Refused if the stage is at another one."},
    "time": {"type": "number", "description": "The time code of the values. The session's without it."})";
constexpr const char* hydra_page = R"(,
    "index": {"type": "string", "description": "The scene index, by the member index of observe_hydra_scenes. The first one, which the renderer reads, without it."},
    "first": {"type": "integer", "minimum": 0, "description": "The first row. From 1 on, pass scene too."},
    "count": {"type": "integer", "minimum": 1, "maximum": 1000, "default": 100},
    "scene": {"type": "integer", "minimum": 0, "description": "The number of the scene that an earlier page gave. Refused if the scene has changed since, which it also does while time passes."})";
constexpr const char* request = R"("request": {"type": "integer", "minimum": 1})";

constexpr std::array entries{
    Entry{"observe.session", "Read the session",
          "The selection, the time, the camera, the display settings, the renderer's settings, and the renderers to "
          "choose from.",
          no_properties, ""},
    Entry{"observe.stage", "Read the stage", "The root layer, default prim, up axis, units, time range and rates.",
          no_properties, ""},
    Entry{"observe.prims", "List prims",
          "A prim and those below it, in the order of the tree. A page can have few rows, even none, while there is a "
          "next one.",
          R"("root": {"type": "string", "default": "/"},
            "levels": {"type": "integer", "minimum": 0, "description": "How far below the root: 1 for its children. All without it."},
            "name": {"type": "string", "description": "Only prims whose name contains this."},
            "inactive": {"type": "boolean"}, "prototypes": {"type": "boolean"},
            "undefined": {"type": "boolean"}, "abstract": {"type": "boolean"},
            "count": {"type": "integer", "minimum": 1, "maximum": 1000, "default": 100},
            "after": {"type": "string", "description": "Continues after this prim. Pass revision too."},
            "revision": {"type": "integer", "minimum": 0})",
          ""},
    Entry{"observe.properties", "List a prim's properties",
          "The attributes and relationships of a prim with short values, and its variant sets.", page, R"("path")"},
    Entry{
        "observe.value", "Read a property's value",
        "All of a property's value by rows: the elements of an array, the targets of a relationship, or the knots of a "
        "spline.",
        page, R"("path")"},
    Entry{"observe.metadata", "Read metadata", "The metadata of a prim, a property or the stage's root.", page,
          R"("path")"},
    Entry{"observe.layers", "Read opinions by layer",
          "The layers that have a say about a prim or property, strongest first, with what they say.", page,
          R"("path")"},
    Entry{"observe.composition", "Read composition arcs", "The arcs that compose a prim.", page, R"("path")"},
    Entry{"observe.presentation", "Read the renderer's figures",
          "Which renderer draws, how its images reach the screen, frame times and memory.", no_properties, ""},
    Entry{"observe.diagnostics", "Read messages", "Warnings and errors that the application told.",
          R"("after": {"type": "integer", "minimum": 0, "description": "The number of the last message that you know."},
            "count": {"type": "integer", "minimum": 1, "maximum": 1000, "default": 100})",
          ""},
    Entry{"observe.hydra_scenes", "List Hydra's scene indices",
          "The steps by which Hydra passes the scene to the renderer: first what the renderer reads, then its inputs, "
          "one level deeper each.",
          no_properties, ""},
    Entry{"observe.hydra_prims", "List prims in Hydra",
          "The children of a prim in a scene index, with Hydra's types, as of the last frame.",
          R"("prim": {"type": "string", "default": "/"})", ""},
    Entry{
        "observe.hydra_sources", "List a prim's data sources in Hydra",
        "What a scene index knows about a prim: the names in the prim itself, or in one of its containers or vectors.",
        R"("prim": {"type": "string"},
            "source": {"type": "array", "items": {"type": "string"}, "description": "The names from the prim down to a container or vector. The prim itself without it."})",
        R"("prim")"},
    Entry{"observe.hydra_value", "Read a value in Hydra",
          "The value of a data source as of the last frame, by the elements of an array or by lines.",
          R"("prim": {"type": "string"},
            "source": {"type": "array", "items": {"type": "string"}, "description": "The names from the prim down, such as xform and matrix."})",
          R"("prim", "source")"},
    Entry{
        "observe.debug_flags", "List OpenUSD's debug flags",
        "The flags that the command debug.flag sets, with what they print and whether they are on. The output goes to "
        "the console, not to you.",
        R"("name": {"type": "string", "description": "Only flags whose name contains this."},
            "after": {"type": "string", "description": "Continues after this flag."},
            "count": {"type": "integer", "minimum": 1, "maximum": 1000, "default": 100})",
        ""},
    Entry{
        "command.list", "List commands",
        "Every command with its arguments, their defaults and choices, and whether you may run it: allow, ask (a person "
        "decides each time) or refuse.",
        no_properties, ""},
    Entry{"command.run", "Run a command",
          "Changes the session or the stage by one command from command_list. Nothing is saved to files. Tells the "
          "outcome: succeeded, failed, refused, or waiting with the number of the request.",
          R"("command": {"type": "string", "description": "Such as time.set."},
            "arguments": {"type": "object", "description": "By name. Those left out keep their defaults."},
            "based_on": {"type": "integer", "minimum": 0,
                "description": "The revision that you have seen. Refused if the stage has changed since."})",
          R"("command")", false},
    Entry{"command.result", "Ask about a waiting command", "The outcome of a command that had to wait for a person.",
          request, R"("request")"},
    Entry{"command.withdraw", "Withdraw a waiting command", "Gives up a command that still waits for a person.",
          request, R"("request")", false},
};

// The two libraries' JSON values. Kumihimo has one kind of number, which holds every whole number up to 2^53; the
// operations' whole numbers count things and stay far below.
JsonValue to_kumihimo(const JsValue& value) {
    if (value.IsObject()) {
        JsonValue::Object result;
        for (const auto& [name, each] : value.GetJsObject()) result.emplace(name, to_kumihimo(each));
        return {std::move(result)};
    }
    if (value.IsArray()) {
        JsonValue::Array result;
        for (const auto& each : value.GetJsArray()) result.push_back(to_kumihimo(each));
        return {std::move(result)};
    }
    if (value.IsString()) return {value.GetString()};
    if (value.IsBool()) return {value.GetBool()};
    if (value.IsUInt64()) return {double(value.GetUInt64())};
    if (value.IsInt()) return {double(value.GetInt64())};
    if (value.IsReal()) return {value.GetReal()};
    return {nullptr};
}
JsValue to_js(const JsonValue& value);
JsObject to_js(const JsonValue::Object& object) {
    JsObject result;
    for (const auto& [name, each] : object) result.emplace(name, to_js(each));
    return result;
}
JsValue to_js(const JsonValue& value) {
    if (const auto* object = std::get_if<JsonValue::Object>(&value.value)) return to_js(*object);
    if (const auto* array = std::get_if<JsonValue::Array>(&value.value)) {
        JsArray result;
        for (const auto& each : *array) result.push_back(to_js(each));
        return result;
    }
    if (const auto* text = std::get_if<std::string>(&value.value)) return JsValue(*text);
    if (const auto* flag = std::get_if<bool>(&value.value)) return JsValue(*flag);
    if (const auto* number = std::get_if<double>(&value.value)) {
        // The operations tell whole numbers from others.
        if (std::abs(*number) <= 9007199254740992. && std::floor(*number) == *number)
            return JsValue(std::int64_t(*number));
        return JsValue(*number);
    }
    return {};
}

// Whether a command did not do what was asked. A command that was withdrawn is refused, as was asked.
bool unsuccessful(std::string_view operation, const JsObject& result) {
    if (operation != "command.run" && operation != "command.result") return false;
    const auto& outcome = result.at("outcome").GetString();
    return outcome == "failed" || outcome == "refused";
}

kumihimo::agent::OperationResult carry_out(automation::Agent& agent, const char* operation,
                                           const JsonValue::Object& arguments) {
    const auto reply = agent.call(operation, to_js(arguments));
    if (const auto result = reply.find("result"); result != reply.end()) {
        auto value = std::get<JsonValue::Object>(to_kumihimo(result->second).value);
        if (unsuccessful(operation, result->second.GetJsObject()))
            return kumihimo::agent::OperationResult::failure(std::move(value));
        return {std::move(value), {}};
    }
    const auto& error = reply.at("error").GetJsObject();
    return {std::nullopt,
            {{error.at("why").GetString(), kumihimo::Severity::error, "", error.at("reason").GetString(), {}}}};
}

[[noreturn]] void fail(const std::vector<kumihimo::Diagnostic>& diagnostics) {
    throw std::runtime_error("Agents cannot connect: " +
                             (diagnostics.empty() ? std::string("no reason is known") : diagnostics.front().message));
}

} // namespace

std::string address(const std::string& name) { return "kumi-usd." + name; }

bool valid_name(const std::string& name) {
    return !name.empty() && kumihimo::agent_rpc::local_address(address(name)).value.has_value();
}

// Nothing of the UI is for agents: one that could operate it would approve its own requests, and one that could read it
// would need no permission to read.
Connection::Connection(kumihimo::authoring::Runtime& runtime, automation::Agent& agent, const std::string& name,
                       std::function<void()> wake)
    : session_(runtime, {.exposure = {.access = kumihimo::agent::Access::none}}), queue_(8, std::move(wake)) {
    for (const auto& entry : entries) {
        const auto refused = session_.offer(
            {.name = entry.operation,
             .title = entry.title,
             .description = entry.description,
             .input_schema =
                 std::string(R"({"type": "object", "additionalProperties": false, "properties": {)") +
                 entry.properties +
                 (std::string_view(entry.operation).starts_with("observe.hydra_") && *entry.properties ? hydra_page
                                                                                                       : "") +
                 R"(}, "required": [)" + entry.required + "]}",
             .reads = entry.reads,
             .run = [&agent, operation = entry.operation](const JsonValue::Object& arguments) {
                 return carry_out(agent, operation, arguments);
             }});
        if (!refused.empty()) fail(refused);
    }
    // Waiting for a UI that is hidden is of no use, and would read it again in every frame.
    auto server = kumihimo::agent_rpc::LocalServer::listen(queue_, address(name), {.max_waits = 0});
    if (!server) fail(server.diagnostics);
    server_ = std::move(*server.value);
}

} // namespace kumiusd::agent
