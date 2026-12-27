#include <workbench/property_rows.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/tf/unicodeUtils.h>
#include <pxr/base/vt/array.h>
#include <pxr/base/vt/streamOut.h>
#include <pxr/base/vt/typeHeaders.h>
#include <pxr/base/vt/visitValue.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/relationship.h>
#pragma warning(pop)
#include <algorithm>
#include <sstream>
#include <string_view>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

constexpr std::size_t text_limit = 240;               // Characters of a value.
constexpr std::size_t shown_whole = 6, shown_end = 3; // Elements of an array, and at each end of a larger one.

// Makes one line of valid UTF-8 with at most `text_limit` characters. Values can hold any bytes.
std::string line(std::string_view text) {
    std::ostringstream result;
    std::size_t length = 0;
    for (const auto character : TfUtf8CodePointView(text)) {
        if (length++ == text_limit) {
            result << "...";
            break;
        }
        const auto code = character.AsUInt32();
        if (code < 0x20 || (code >= 0x7f && code < 0xa0) || code == 0x2028 || code == 0x2029)
            result << ' ';
        else
            result << character;
    }
    return result.str();
}

template<class T> std::string describe(const T& value) {
    std::ostringstream text;
    VtStreamOut(value, text);
    return line(text.str());
}
std::string describe(bool value) { return value ? "true" : "false"; } // VtStreamOut writes a number.
std::string describe(const std::string& value) { return line(value); }
std::string describe(const TfToken& value) { return line(value.GetString()); }

// Looks only at the elements it shows, however many there are.
template<class Elements> std::string describe_elements(const Elements& elements) {
    const std::size_t size = elements.size();
    std::string text;
    for (std::size_t i = 0; i < size; ++i) {
        if (i) text += ", ";
        if (size > shown_whole && i == shown_end) {
            text += "..., ";
            i = size - shown_end;
        }
        text += describe(elements[i]);
    }
    return text;
}

struct Describe {
    std::string type; // The attribute's, without its brackets.

    template<class T> std::string operator()(const T& value) const { return describe(value); }
    template<class T> std::string operator()(const VtArray<T>& array) const {
        return line(type + "[" + std::to_string(array.size()) + "]" +
                    (array.empty() ? "" : ": [" + describe_elements(array) + "]"));
    }
};

void read_value(const UsdAttribute& attribute, double time, PropertyRow& row) {
    VtValue value;
    row.value.clear();
    if (attribute.Get(&value, time)) {
        row.state = PropertyRow::State::value;
        row.value = VtVisitValue(value, Describe{attribute.GetTypeName().GetScalarType().GetAsToken().GetString()});
    } else {
        const bool blocked = attribute.GetResolveInfo(time).ValueIsBlocked();
        row.state = blocked ? PropertyRow::State::blocked : PropertyRow::State::none;
    }
}

} // namespace

PropertyRows read_property_rows(const UsdStageRefPtr& stage, const SdfPath& path, double time, Revision revision) {
    PropertyRows result{.revision = revision, .time = time};
    const auto prim = stage && !path.IsEmpty() ? stage->GetPrimAtPath(path) : UsdPrim();
    if (!prim) return result;
    result.prim = path;
    for (const auto& property : prim.GetProperties()) {
        PropertyRow row{.name = property.GetName().GetString()};
        SdfPathVector targets;
        if (const auto attribute = property.As<UsdAttribute>()) {
            row.animated = attribute.ValueMightBeTimeVarying();
            read_value(attribute, time, row);
            attribute.GetConnections(&targets);
        } else if (const auto relationship = property.As<UsdRelationship>()) {
            row.relationship = true;
            relationship.GetTargets(&targets);
        }
        row.targets = line(describe_elements(targets));
        result.rows.push_back(std::move(row));
    }
    std::ranges::stable_sort(result.rows, {}, [](const PropertyRow& row) { return TfStringToLowerAscii(row.name); });
    return result;
}

bool animated(const PropertyRows& rows) { return std::ranges::any_of(rows.rows, &PropertyRow::animated); }

PropertyRows at_time(PropertyRows rows, const UsdStageRefPtr& stage, double time) {
    rows.time = time;
    const auto prim = stage && !rows.prim.IsEmpty() ? stage->GetPrimAtPath(rows.prim) : UsdPrim();
    if (!prim) return rows; // It is gone, which is not settled yet.
    for (auto& row : rows.rows)
        if (row.animated)
            if (const auto attribute = prim.GetAttribute(TfToken(row.name))) read_value(attribute, time, row);
    return rows;
}

} // namespace kumiusd::workbench
