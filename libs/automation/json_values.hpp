#pragma once

#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/base/js/value.h>
#include <pxr/base/tf/unicodeUtils.h>
#pragma warning(pop)
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <type_traits>

// How values are spelled in JSON, for the other files of this library. Bytes that are not UTF-8 are replaced, because
// JSON cannot hold them. Reading throws std::runtime_error with the rest of a sentence about the value.
namespace kumiusd::automation {

PXR_NAMESPACE_USING_DIRECTIVE
using namespace workbench;

// ---- Names -------------------------------------------------------------------------------------------------------

// Each enumeration's names, in the order of its values.
constexpr auto names_of(PickMode) { return std::array{"prims", "models", "instances", "prototypes"}; }
constexpr auto names_of(Shading) {
    return std::array{"wireframe", "wireframe_on_surface", "smooth",       "flat", "points",
                      "geometry",  "geometry_smooth",      "geometry_flat"};
}
constexpr auto names_of(Complexity) { return std::array{"low", "medium", "high", "very_high"}; }
constexpr auto names_of(Visibility) { return std::array{"inherited", "invisible", "visible", "only", "from_files"}; }
constexpr auto names_of(ModelDrawMode) { return std::array{"default", "cards", "bounds", "origin", "from_files"}; }
constexpr auto names_of(CameraMask) { return std::array{"none", "partial", "full"}; }
constexpr auto names_of(Background) { return std::array{"black", "dark_grey", "light_grey", "white"}; }

// Gives a visitor the name and place of each member. Both directions use this, so that they agree.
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

template<class V> void fields(CameraGuides& guides, V&& visit) {
    visit("mask", guides.mask);
    visit("frame", guides.frame);
    visit("reticles_inside", guides.reticles_inside);
    visit("reticles_outside", guides.reticles_outside);
}
template<class V> void fields(Clipping& clipping, V&& visit) {
    visit("automatic", clipping.automatic);
    visit("near", clipping.near_plane);
    visit("far", clipping.far_plane);
}

// ---- Writing -----------------------------------------------------------------------------------------------------

inline JsValue write(bool value) { return JsValue(value); }
inline JsValue write(int value) { return JsValue(value); }
inline JsValue write(std::int64_t value) { return JsValue(value); }
inline JsValue write(std::uint64_t value) { return JsValue(value); }
inline JsValue write(double value) {
    // JSON has no numbers for these, but a command that was refused for one is recorded too.
    if (std::isfinite(value)) return JsValue(value);
    return JsValue(std::isnan(value) ? "nan" : value > 0 ? "inf" : "-inf");
}
inline JsValue write(const std::string& value) {
    std::ostringstream text;
    for (const auto character : TfUtf8CodePointView(value)) text << character;
    return JsValue(text.str());
}
inline JsValue write(const TfToken& value) { return write(value.GetString()); }
inline JsValue write(const SdfPath& value) { return write(value.GetString()); }
inline JsValue write(const SdfPathVector& values) {
    JsArray result;
    for (const auto& value : values) result.push_back(write(value));
    return result;
}
inline JsValue write(const std::vector<std::string>& values) {
    JsArray result;
    for (const auto& value : values) result.push_back(write(value));
    return result;
}
template<class T> JsValue write(const std::optional<T>& value) { return value ? write(*value) : JsValue(); }
inline JsValue write(const Instances& instances) {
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
inline JsValue write(const std::vector<std::pair<TfToken, SettingValue>>& settings) {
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

[[noreturn]] inline void fail(const std::string& message) { throw std::runtime_error(message); }

inline void read(const JsValue& from, bool& value) {
    if (!from.IsBool()) fail("is not true or false");
    value = from.GetBool();
}
inline void read(const JsValue& from, std::int64_t& value) {
    // The parser gives every number that is not negative as an unsigned one.
    if (from.IsUInt64() ? from.GetUInt64() > std::uint64_t(std::numeric_limits<std::int64_t>::max()) : !from.IsInt())
        fail("is not a whole number in range");
    value = from.IsUInt64() ? std::int64_t(from.GetUInt64()) : from.GetInt64();
}
inline void read(const JsValue& from, std::uint64_t& value) {
    if (!from.IsUInt64() && !(from.IsInt() && from.GetInt64() >= 0)) fail("is not a whole number from 0");
    value = from.IsUInt64() ? from.GetUInt64() : std::uint64_t(from.GetInt64());
}
inline void read(const JsValue& from, int& value) {
    std::int64_t wide = 0;
    read(from, wide);
    if (wide < std::numeric_limits<int>::min() || wide > std::numeric_limits<int>::max())
        fail("is not a whole number in range");
    value = int(wide);
}
inline void read(const JsValue& from, double& value) {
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
inline void read(const JsValue& from, std::string& value) {
    if (!from.IsString()) fail("is not a text");
    value = from.GetString();
}
inline void read(const JsValue& from, TfToken& value) {
    std::string text;
    read(from, text);
    value = TfToken(text);
}
inline void read(const JsValue& from, SdfPath& value) {
    std::string text;
    read(from, text);
    if (!text.empty() && !SdfPath::IsValidPathString(text)) fail("is not a path");
    value = text.empty() ? SdfPath() : SdfPath(text);
}
inline const JsArray& array(const JsValue& from) {
    if (!from.IsArray()) fail("is not a list");
    return from.GetJsArray();
}
inline const JsObject& object(const JsValue& from) {
    if (!from.IsObject()) fail("is not an object");
    return from.GetJsObject();
}
inline void read(const JsValue& from, SdfPathVector& values) {
    values.clear();
    for (const auto& each : array(from)) read(each, values.emplace_back());
}
inline void read(const JsValue& from, std::vector<std::string>& values) {
    values.clear();
    for (const auto& each : array(from)) read(each, values.emplace_back());
}
template<class T> void read(const JsValue& from, std::optional<T>& value) {
    if (from.IsNull())
        value.reset();
    else
        read(from, value.emplace());
}
inline void read(const JsValue& from, Instances& instances) {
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
inline void read(const JsValue& from, std::vector<std::pair<TfToken, SettingValue>>& settings) {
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

// Reads the members of an object into the places that `fields` gives a visitor. A member that is left out keeps its
// value. `what` names the object in messages.
template<class F> void read_members(const JsObject& members, const std::string& what, F&& fields) {
    std::size_t known = 0;
    fields([&](const char* name, auto& value) {
        const auto found = members.find(name);
        if (found == members.end()) return;
        ++known;
        try {
            read(found->second, value);
        } catch (const std::runtime_error& error) {
            fail("The argument " + std::string(name) + " of " + what + " " + error.what());
        }
    });
    if (known != members.size()) fail(what + " has an argument that it does not know");
}
template<class F> JsObject write_members(F&& fields) {
    JsObject result;
    fields([&](const char* name, auto& value) { result[name] = write(value); });
    return result;
}

} // namespace kumiusd::automation
