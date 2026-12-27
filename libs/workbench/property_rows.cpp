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
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/usd/relationship.h>
#include <pxr/usd/usd/variantSets.h>
#pragma warning(pop)
#include <algorithm>
#include <sstream>
#include <string_view>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

std::string one_line(std::string_view text) {
    constexpr std::size_t limit = 240;
    std::ostringstream result;
    std::size_t length = 0;
    for (const auto character : TfUtf8CodePointView(text)) {
        if (length++ == limit) {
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

namespace {

constexpr std::size_t shown_whole = 6, shown_end = 3; // Elements of an array, and at each end of a larger one.

template<class T> std::string describe(const T& value) {
    std::ostringstream text;
    VtStreamOut(value, text);
    return one_line(text.str());
}
std::string describe(bool value) { return value ? "true" : "false"; } // VtStreamOut writes a number.
std::string describe(const std::string& value) { return one_line(value); }
std::string describe(const TfToken& value) { return one_line(value.GetString()); }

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
        return one_line(type + "[" + std::to_string(array.size()) + "]" +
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

std::vector<VariantSetRow> read_variant_sets(const UsdPrim& prim) {
    std::vector<VariantSetRow> result;
    const auto sets = prim.GetVariantSets();
    auto selections = sets.GetAllVariantSelections();
    const auto spec = prim.GetStage()->GetSessionLayer()->GetPrimAtPath(prim.GetPath());
    const auto in_session = [&](const std::string& name) {
        return spec && spec->GetVariantSelections().count(name) > 0;
    };
    for (const auto& name : sets.GetNames()) {
        const auto set = sets.GetVariantSet(name);
        result.push_back({name, set.GetVariantNames(), set.GetVariantSelection(), in_session(name)});
        selections.erase(name);
    }
    // As in usdview, also those that select nothing, because they can explain what is missing.
    for (const auto& [name, selection] : selections) result.push_back({name, {}, selection, in_session(name)});
    return result;
}

} // namespace

PropertyRows read_property_rows(const UsdStageRefPtr& stage, const SdfPath& path, double time, Revision revision) {
    PropertyRows result{.revision = revision, .time = time};
    const auto prim = stage && !path.IsEmpty() ? stage->GetPrimAtPath(path) : UsdPrim();
    if (!prim) return result;
    result.prim = path;
    result.variant_sets = read_variant_sets(prim);
    result.in_instance = prim.IsInstanceProxy() || prim.IsInPrototype();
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
        row.targets = one_line(describe_elements(targets));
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
