#include <workbench/property_rows.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/usd/relationship.h>
#include <pxr/usd/usd/variantSets.h>
#pragma warning(pop)
#include <algorithm>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

void read_value(const UsdAttribute& attribute, double time, PropertyRow& row) {
    VtValue value;
    row.value.clear();
    if (attribute.Get(&value, time)) {
        row.state = PropertyRow::State::value;
        row.value = describe(value, attribute.GetTypeName().GetScalarType().GetAsToken().GetString());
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
        row.targets = describe(targets);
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
