#include <automation/agent.hpp>
#include <automation/command_text.hpp>
#include <automation/command_trace.hpp>
#pragma warning(push, 0)
#include <pxr/base/arch/hash.h>
#include <pxr/base/js/json.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/usd/ar/packageUtils.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <array>
#include <istream>
#include <algorithm>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::automation {

using usd::Diagnostic;
using namespace workbench;

namespace {

constexpr int version = 1;
constexpr std::array sources{"unknown", "person", "agent", "command_line", "test"};
constexpr std::array outcomes{"succeeded", "failed", "refused"};
constexpr std::array permissions{"refuse", "ask", "allow"};
constexpr std::array severities{"warning", "error"};

std::filesystem::path path_of(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

const JsValue& get(const JsObject& object, const char* name) {
    const auto found = object.find(name);
    if (found == object.end()) throw std::runtime_error(std::string("There is no ") + name);
    return found->second;
}
template<class T> T get_as(const JsObject& object, const char* name) {
    const auto& value = get(object, name);
    bool right = value.Is<T>();
    if constexpr (std::is_same_v<T, double>) right = right || value.IsInt() || value.IsUInt64();
    if constexpr (std::is_same_v<T, std::uint64_t>) right = right || (value.IsInt() && value.GetInt64() >= 0);
    if (!right) throw std::runtime_error(std::string(name) + " is of another type");
    if constexpr (std::is_same_v<T, double>)
        if (!value.IsReal()) return value.IsUInt64() ? double(value.GetUInt64()) : double(value.GetInt64());
    if constexpr (std::is_same_v<T, std::uint64_t>)
        if (!value.IsUInt64()) return std::uint64_t(value.GetInt64());
    return value.Get<T>();
}
template<class E, std::size_t N>
E get_name(const JsObject& object, const char* name, const std::array<const char*, N>& names) {
    const auto text = get_as<std::string>(object, name);
    for (std::size_t i = 0; i < N; ++i)
        if (text == names[i]) return E(i);
    throw std::runtime_error(std::string(name) + " is not one of the known names");
}

std::string line_of(const JsValue& value) {
    std::ostringstream text;
    JsWriter writer(text);
    JsWriteValue(&writer, value);
    return text.str();
}

JsObject parse(const std::string& line) {
    JsParseError error;
    const auto value = JsParseString(line, &error);
    if (!value.IsObject())
        throw std::runtime_error(error.reason.empty() ? "It is not a JSON object" : "It is not JSON: " + error.reason);
    return value.GetJsObject();
}

// The file for a layer, also for one in a package.
std::string file_of(const SdfLayerHandle& layer) {
    const auto& path = layer->GetRealPath();
    return ArIsPackageRelativePath(path) ? ArSplitPackageRelativePathOuter(path).first : path;
}

} // namespace

Input read_input(const UsdStageRefPtr& stage) {
    std::set<std::string> paths;
    for (const auto& layer : stage->GetUsedLayers())
        if (const auto path = file_of(layer); !path.empty()) paths.insert(path);
    using File = std::tuple<std::string, std::uint64_t, std::uint64_t>; // Name, size and hash of the content.
    std::multiset<File> files;                                          // In an order that directories do not change.
    std::string content;
    for (const auto& path : paths) {
        std::ifstream file(path_of(path), std::ios::binary | std::ios::ate);
        const auto size = file ? std::uint64_t(file.tellg()) : 0;
        content.resize(std::size_t(std::min<std::uint64_t>(size, Input::file_limit)));
        file.seekg(0);
        file.read(content.data(), std::streamsize(content.size()));
        files.emplace(TfGetBaseName(path), size, ArchHash64(content.data(), content.size()));
    }
    Input result{.files = files.size()};
    for (const auto& [name, size, hash] : files) {
        const auto text = name + '\n' + std::to_string(size) + '\n' + std::to_string(hash);
        result.digest = ArchHash64(text.data(), text.size(), result.digest);
    }
    return result;
}

std::string write_entry(const TraceEntry& entry) {
    const auto& [request, before, time, result, input, permission] = entry;
    JsArray diagnostics;
    for (const auto& [severity, message] : result.diagnostics)
        diagnostics.push_back(JsObject{{"severity", JsValue(severities.at(std::size_t(severity)))},
                                       {"message", JsValue(one_line(message, 4000))}});
    JsObject object{{"command", JsValue(std::string(id(request.command)))},
                    {"arguments", write_arguments(request.command)},
                    {"source", JsValue(sources.at(std::size_t(request.source)))},
                    {"before", JsValue(before)},
                    {"time", JsValue(time)},
                    {"outcome", JsValue(outcomes.at(std::size_t(result.outcome)))},
                    {"diagnostics", diagnostics},
                    {"after", JsValue(result.revision)}};
    if (permission) object["permission"] = JsValue(permissions.at(std::size_t(*permission)));
    if (request.approved) object["approved"] = JsValue(true);
    if (request.revision) object["based_on"] = JsValue(*request.revision);
    if (input)
        object["input"] = JsObject{{"files", JsValue(std::uint64_t(input->files))}, {"digest", JsValue(input->digest)}};
    return line_of(object);
}

TraceEntry read_entry(const std::string& line) {
    const auto object = parse(line);
    TraceEntry entry{
        .request = {read_command(get_as<std::string>(object, "command"), get_as<JsObject>(object, "arguments"))},
        .before = get_as<std::uint64_t>(object, "before"),
        .time = get_as<double>(object, "time"),
        .result = {.outcome = get_name<Outcome>(object, "outcome", outcomes),
                   .revision = get_as<std::uint64_t>(object, "after")}};
    entry.request.source = get_name<Source>(object, "source", sources);
    if (object.contains("permission")) entry.permission = get_name<Permission>(object, "permission", permissions);
    if (object.contains("approved")) entry.request.approved = get_as<bool>(object, "approved");
    if (object.contains("based_on")) entry.request.revision = get_as<std::uint64_t>(object, "based_on");
    for (const auto& each : get_as<JsArray>(object, "diagnostics")) {
        if (!each.IsObject()) throw std::runtime_error("One of the diagnostics is not an object");
        const auto& diagnostic = each.GetJsObject();
        entry.result.diagnostics.push_back({get_name<Diagnostic::Severity>(diagnostic, "severity", severities),
                                            get_as<std::string>(diagnostic, "message")});
    }
    if (object.contains("input")) {
        const auto input = get_as<JsObject>(object, "input");
        entry.input = Input{std::size_t(get_as<std::uint64_t>(input, "files")), get_as<std::uint64_t>(input, "digest")};
    }
    return entry;
}

TraceRecorder::TraceRecorder(const std::filesystem::path& path) : file_(path, std::ios::binary) {
    file_ << line_of(JsObject{{"trace", JsValue("kumi-usd commands")}, {"version", JsValue(version)}}) << '\n'
          << std::flush;
    if (!file_) throw std::runtime_error("Cannot write the trace");
}

void TraceRecorder::record(Workbench& workbench) {
    workbench.report_to([this](const Workbench& from, const Executed& executed) {
        TraceEntry entry{executed.request, executed.before, executed.time, executed.result, {}, executed.permission};
        if (kind(executed.request.command) == Kind::external_access && executed.result.outcome == Outcome::succeeded)
            entry.input = read_input(from.stage());
        file_ << write_entry(entry) << '\n' << std::flush;
    });
}

void TraceRecorder::record(Agent& agent) {
    agent.report_to([this](const std::string& operation, const JsObject& arguments, const JsObject& reply) {
        JsObject object{{"call", JsValue(operation)}, {"arguments", arguments}};
        const auto error = reply.find("error");
        object["answered"] = JsValue(error == reply.end());
        if (error != reply.end()) object["error"] = error->second;
        file_ << line_of(object) << '\n' << std::flush;
    });
}

std::vector<TraceEntry> read_trace(std::istream& stream) {
    std::vector<TraceEntry> result;
    std::string line;
    std::size_t number = 1;
    for (; std::getline(stream, line); ++number) {
        if (stream.eof() && number > 1) break; // The program ended while it wrote this.
        try {
            if (number > 1) {
                if (parse(line).contains("call")) continue; // Its command, if any, has a line of its own.
                result.push_back(read_entry(line));
                continue;
            }
            const auto head = parse(line);
            if (get_as<std::string>(head, "trace") != "kumi-usd commands" || get_as<int>(head, "version") != version)
                throw std::runtime_error("It is not a trace of this version");
        } catch (const std::runtime_error& error) {
            throw std::runtime_error("Line " + std::to_string(number) + " of the trace: " + error.what());
        }
    }
    if (number == 1) throw std::runtime_error("The trace is empty");
    return result;
}

std::vector<TraceEntry> read_trace(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot read the trace");
    return read_trace(file);
}

std::vector<Difference> repeat(const std::vector<TraceEntry>& entries, Workbench& workbench, const std::string& stage,
                               const std::function<void(const TraceEntry&)>& after) {
    std::vector<Difference> differences;
    bool replaced = stage.empty();
    workbench.settle();
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const auto differs = [&](std::string what) { differences.push_back({i, std::move(what)}); };
        auto request = entry.request;
        if (auto* open = std::get_if<OpenStage>(&request.command); open && !std::exchange(replaced, true))
            open->path = stage;
        const auto last = workbench.revision();
        workbench.settle();
        const auto before = workbench.revision();
        const auto recorded_gap = i ? entry.before - entries[i - 1].result.revision : 0;
        if (recorded_gap != 0) differs("Something other than a command had changed the stage before it");
        if (before != last) differs("Something other than a command changed the stage before it, unlike then");
        // Time passed between the commands. Nothing else that they depend on did.
        if (workbench.stage() && workbench.time() != entry.time) workbench.execute({SetTime{entry.time}});
        // As far behind the stage as it was, so that it is refused or accepted for the same reason.
        if (request.revision) request.revision = before - (entry.before - *request.revision);
        const auto own = workbench.permissions();
        if (request.source == Source::agent) {
            auto then = own;
            then.of(kind(request.command)) = entry.permission.value_or(Permission::allow); // Older traces do not tell.
            workbench.grant(then);
        }
        const auto result = workbench.execute(request);
        workbench.grant(own);
        if (result.outcome != entry.result.outcome)
            differs(std::string("It ") + outcomes.at(std::size_t(result.outcome)) + ", not " +
                    outcomes.at(std::size_t(entry.result.outcome)) +
                    (result.diagnostics.empty() ? "" : ": " + one_line(result.diagnostics.back().message)));
        else if (!std::ranges::equal(result.diagnostics, entry.result.diagnostics, {}, &Diagnostic::severity,
                                     &Diagnostic::severity))
            differs("It gave " + std::to_string(result.diagnostics.size()) + " messages, not " +
                    std::to_string(entry.result.diagnostics.size()) + ", or others");
        if (result.revision - before != entry.result.revision - entry.before)
            differs("It changed the stage " + std::to_string(result.revision - before) + " times, not " +
                    std::to_string(entry.result.revision - entry.before));
        if (entry.input && result.outcome == Outcome::succeeded && read_input(workbench.stage()) != *entry.input)
            differs("The files of the stage are not the same");
        // A frame would now ask for the view, which chooses it when it is first asked for.
        if (workbench.stage()) (void)workbench.camera();
        if (after) after(entry);
    }
    return differences;
}

} // namespace kumiusd::automation
