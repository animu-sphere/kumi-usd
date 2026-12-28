#include <automation/command_text.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/unicodeUtils.h>
#pragma warning(pop)
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <type_traits>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::automation {

using namespace workbench;

namespace {

// ---- Names -------------------------------------------------------------------------------------------------------

// Each enumeration's names, in the order of its values.
constexpr auto names_of(PickMode) { return std::array{"prims", "models", "instances", "prototypes"}; }
constexpr auto names_of(Shading) {
    return std::array{"wireframe", "wireframe_on_surface", "smooth",       "flat", "points",
                      "geometry",  "geometry_smooth",      "geometry_flat"};
}
constexpr auto names_of(Complexity) { return std::array{"low", "medium", "high", "very_high"}; }
constexpr auto names_of(Background) { return std::array{"black", "dark_grey", "light_grey", "white"}; }

// Gives a visitor the name and place of each argument. Both directions use this, so that they agree.
template<class V> void fields(PrimKinds& kinds, V&& visit) {
    visit("inactive", kinds.inactive);
    visit("prototypes", kinds.prototypes);
    visit("undefined", kinds.undefined);
    visit("abstract", kinds.abstract);
}
template<class V> void fields(Purposes& purposes, V&& visit) {
    visit("guide", purposes.guide);
    visit("proxy", purposes.proxy);
    visit("render", purposes.render);
}
template<class V> void fields(Lights& lights, V&& visit) {
    visit("scene", lights.scene);
    visit("camera", lights.camera);
    visit("dome", lights.dome);
    visit("dome_visible", lights.dome_visible);
}
template<class V> void fields(BoundingBoxes& boxes, V&& visit) {
    visit("shown", boxes.shown);
    visit("aligned", boxes.aligned);
    visit("oriented", boxes.oriented);
    visit("during_playback", boxes.during_playback);
}
template<class V> void fields(HeadsUp& heads_up, V&& visit) {
    visit("shown", heads_up.shown);
    visit("performance", heads_up.performance);
    visit("camera", heads_up.camera);
    visit("gpu", heads_up.gpu);
    visit("subtree", heads_up.subtree);
}
template<class V> void fields(OpenStage& command, V&& visit) {
    visit("path", command.path);
    visit("camera", command.camera);
    visit("payloads", command.payloads);
    visit("mask", command.mask);
}
template<class V> void fields(ReopenStage&, V&&) {}
template<class V> void fields(ReloadLayers&, V&&) {}
template<class V> void fields(LoadPrims& command, V&& visit) {
    visit("paths", command.paths);
    visit("loaded", command.loaded);
}
template<class V> void fields(SetVariant& command, V&& visit) {
    visit("prim", command.prim);
    visit("variant_set", command.variant_set);
    visit("variant", command.variant);
}
template<class V> void fields(SelectPrims& command, V&& visit) {
    visit("paths", command.paths);
    visit("instances", command.instances);
}
template<class V> void fields(SetPickMode& command, V&& visit) { visit("mode", command.mode); }
template<class V> void fields(ShowPrimInfo& command, V&& visit) { visit("shown", command.shown); }
template<class V> void fields(SelectProperty& command, V&& visit) { visit("name", command.name); }
template<class V> void fields(ExpandPrim& command, V&& visit) {
    visit("path", command.path);
    visit("expanded", command.expanded);
}
template<class V> void fields(SearchPrims& command, V&& visit) { visit("text", command.text); }
template<class V> void fields(ShowPrimKinds& command, V&& visit) { fields(command.kinds, visit); }
template<class V> void fields(SliceValue& command, V&& visit) {
    visit("start", command.slice.start);
    visit("stop", command.slice.stop);
    visit("step", command.slice.step);
}
template<class V> void fields(SetTime& command, V&& visit) { visit("time", command.time); }
template<class V> void fields(SetPlaying& command, V&& visit) { visit("playing", command.playing); }
template<class V> void fields(StepTime& command, V&& visit) { visit("frames", command.frames); }
template<class V> void fields(SetPlaybackRange& command, V&& visit) {
    visit("start", command.range.start);
    visit("end", command.range.end);
}
template<class V> void fields(UseCamera& command, V&& visit) { visit("camera", command.camera); }
template<class V> void fields(OrbitCamera& command, V&& visit) {
    visit("left", command.left);
    visit("up", command.up);
}
template<class V> void fields(PanCamera& command, V&& visit) {
    visit("right", command.right);
    visit("up", command.up);
}
template<class V> void fields(ZoomCamera& command, V&& visit) { visit("factor", command.factor); }
template<class V> void fields(FrameSelection&, V&&) {}
template<class V> void fields(ResetCamera&, V&&) {}
template<class V> void fields(SetShading& command, V&& visit) { visit("shading", command.shading); }
template<class V> void fields(SetComplexity& command, V&& visit) { visit("complexity", command.complexity); }
template<class V> void fields(ShowPurposes& command, V&& visit) { fields(command.purposes, visit); }
template<class V> void fields(SetLights& command, V&& visit) { fields(command.lights, visit); }
template<class V> void fields(ShowBoundingBoxes& command, V&& visit) { fields(command.boxes, visit); }
template<class V> void fields(SetBackground& command, V&& visit) { visit("background", command.background); }
template<class V> void fields(ShowHeadsUp& command, V&& visit) { fields(command.heads_up, visit); }
template<class V> void fields(ShowOutput& command, V&& visit) { visit("output", command.output); }
template<class V> void fields(SetRendererSettings& command, V&& visit) { visit("values", command.values); }
template<class V> void fields(PauseRenderer& command, V&& visit) { visit("paused", command.paused); }
template<class V> void fields(StopRenderer& command, V&& visit) { visit("stopped", command.stopped); }

// ---- Writing -----------------------------------------------------------------------------------------------------

JsValue write(bool value) { return JsValue(value); }
JsValue write(int value) { return JsValue(value); }
JsValue write(std::int64_t value) { return JsValue(value); }
JsValue write(double value) {
    // JSON has no numbers for these, but a command that was refused for one is recorded too.
    if (std::isfinite(value)) return JsValue(value);
    return JsValue(std::isnan(value) ? "nan" : value > 0 ? "inf" : "-inf");
}
JsValue write(const std::string& value) {
    std::ostringstream text;
    for (const auto character : TfUtf8CodePointView(value)) text << character;
    return JsValue(text.str());
}
JsValue write(const TfToken& value) { return write(value.GetString()); }
JsValue write(const SdfPath& value) { return write(value.GetString()); }
JsValue write(const SdfPathVector& values) {
    JsArray result;
    for (const auto& value : values) result.push_back(write(value));
    return result;
}
JsValue write(const std::optional<std::int64_t>& value) { return value ? write(*value) : JsValue(); }
JsValue write(const Instances& instances) {
    JsObject result;
    for (const auto& [path, indices] : instances) {
        JsArray list;
        for (const auto index : indices) list.push_back(write(index));
        result[path.GetString()] = list;
    }
    return result;
}
template<class E>
    requires std::is_enum_v<E>
JsValue write(E value) {
    return JsValue(names_of(E{}).at(std::size_t(value)));
}
// With its type, because a renderer's setting takes no other one.
JsValue write(const std::vector<std::pair<TfToken, SettingValue>>& settings) {
    constexpr std::array types{"bool", "int", "float", "string"}; // In the order of SettingValue.
    JsArray result;
    for (const auto& [key, value] : settings)
        result.push_back(JsObject{{"key", write(key)},
                                  {"type", JsValue(types.at(value.index()))},
                                  {"value", std::visit(
                                                [](const auto& each) {
                                                    if constexpr (std::is_same_v<std::decay_t<decltype(each)>, float>)
                                                        return write(double(each));
                                                    else
                                                        return write(each);
                                                },
                                                value)}});
    return result;
}

// ---- Reading -----------------------------------------------------------------------------------------------------

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

void read(const JsValue& from, bool& value) {
    if (!from.IsBool()) fail("is not true or false");
    value = from.GetBool();
}
void read(const JsValue& from, std::int64_t& value) {
    // The parser gives every number that is not negative as an unsigned one.
    if (from.IsUInt64() ? from.GetUInt64() > std::uint64_t(std::numeric_limits<std::int64_t>::max()) : !from.IsInt())
        fail("is not a whole number in range");
    value = from.IsUInt64() ? std::int64_t(from.GetUInt64()) : from.GetInt64();
}
void read(const JsValue& from, int& value) {
    std::int64_t wide = 0;
    read(from, wide);
    if (wide < std::numeric_limits<int>::min() || wide > std::numeric_limits<int>::max())
        fail("is not a whole number in range");
    value = int(wide);
}
void read(const JsValue& from, double& value) {
    using limits = std::numeric_limits<double>;
    const auto text = from.IsString() ? from.GetString() : std::string();
    if (from.IsReal() || from.IsInt() || from.IsUInt64())
        value = from.IsReal() ? from.GetReal() : from.IsUInt64() ? double(from.GetUInt64()) : double(from.GetInt64());
    else if (text == "inf" || text == "-inf")
        value = text == "inf" ? limits::infinity() : -limits::infinity();
    else if (text == "nan")
        value = limits::quiet_NaN();
    else
        fail("is not a number");
}
void read(const JsValue& from, std::string& value) {
    if (!from.IsString()) fail("is not a text");
    value = from.GetString();
}
void read(const JsValue& from, TfToken& value) {
    std::string text;
    read(from, text);
    value = TfToken(text);
}
void read(const JsValue& from, SdfPath& value) {
    std::string text;
    read(from, text);
    if (!text.empty() && !SdfPath::IsValidPathString(text)) fail("is not a path");
    value = text.empty() ? SdfPath() : SdfPath(text);
}
const JsArray& array(const JsValue& from) {
    if (!from.IsArray()) fail("is not a list");
    return from.GetJsArray();
}
const JsObject& object(const JsValue& from) {
    if (!from.IsObject()) fail("is not an object");
    return from.GetJsObject();
}
void read(const JsValue& from, SdfPathVector& values) {
    values.clear();
    for (const auto& each : array(from)) read(each, values.emplace_back());
}
void read(const JsValue& from, std::optional<std::int64_t>& value) {
    if (from.IsNull())
        value.reset();
    else
        read(from, value.emplace());
}
void read(const JsValue& from, Instances& instances) {
    instances.clear();
    for (const auto& [key, indices] : object(from)) {
        SdfPath path;
        read(JsValue(key), path);
        auto& of_prim = instances[path];
        for (const auto& each : array(indices)) {
            int index = 0;
            read(each, index);
            of_prim.insert(index);
        }
    }
}
template<class E>
    requires std::is_enum_v<E>
void read(const JsValue& from, E& value) {
    std::string text;
    read(from, text);
    constexpr auto names = names_of(E{});
    for (std::size_t i = 0; i < names.size(); ++i)
        if (text == names[i]) {
            value = E(i);
            return;
        }
    fail("is not one of the known names");
}
void read(const JsValue& from, std::vector<std::pair<TfToken, SettingValue>>& settings) {
    settings.clear();
    for (const auto& each : array(from)) {
        const auto& setting = object(each);
        const auto get = [&](const char* name, auto value) {
            const auto found = setting.find(name);
            if (found == setting.end()) fail(std::string("has a setting without its ") + name);
            read(found->second, value);
            return value;
        };
        if (setting.size() != 3) fail("has a setting with something other than key, type and value");
        const auto key = get("key", TfToken());
        const auto type = get("type", std::string());
        if (type == "bool")
            settings.emplace_back(key, get("value", false));
        else if (type == "int")
            settings.emplace_back(key, get("value", 0));
        else if (type == "float")
            settings.emplace_back(key, float(get("value", 0.)));
        else if (type == "string")
            settings.emplace_back(key, get("value", std::string()));
        else
            fail("has a setting of an unknown type");
    }
}

template<class C> Command read_as(const JsObject& arguments) {
    C command;
    std::size_t known = 0;
    fields(command, [&](const char* name, auto& value) {
        const auto found = arguments.find(name);
        if (found == arguments.end()) return;
        ++known;
        try {
            read(found->second, value);
        } catch (const std::runtime_error& error) {
            fail("The argument " + std::string(name) + " of " + std::string(C::id) + " " + error.what());
        }
    });
    if (known != arguments.size()) fail(std::string(C::id) + " has an argument that it does not know");
    return command;
}

template<std::size_t I = 0> Command read_any(std::string_view id, const JsObject& arguments) {
    if constexpr (I == std::variant_size_v<Command>) {
        fail("There is no command with this ID");
    } else {
        using C = std::variant_alternative_t<I, Command>;
        return id == C::id ? read_as<C>(arguments) : read_any<I + 1>(id, arguments);
    }
}

} // namespace

JsObject write_arguments(const Command& command) {
    JsObject result;
    std::visit([&](auto copy) { fields(copy, [&](const char* name, auto& value) { result[name] = write(value); }); },
               command);
    return result;
}

Command read_command(std::string_view id, const JsObject& arguments) { return read_any(id, arguments); }

} // namespace kumiusd::automation
