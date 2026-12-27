#include <workbench/composition_rows.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/enum.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/vt/dictionary.h>
#include <pxr/usd/ar/resolverContextBinder.h>
#include <pxr/usd/pcp/layerStack.h>
#include <pxr/usd/pcp/node.h>
#include <pxr/usd/pcp/primIndex.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/layerTree.h>
#include <pxr/usd/sdf/layerUtils.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/relationshipSpec.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/inherits.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/relationship.h>
#pragma warning(pop)
#include <algorithm>
#include <array>
#include <iterator>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

// The prim, property or pseudo-root at a path, or nothing.
UsdObject object_at(const UsdStageRefPtr& stage, const SdfPath& path) {
    return stage && !path.IsEmpty() ? stage->GetObjectAtPath(path) : UsdObject();
}

std::string name_of(const UsdStageRefPtr& stage, const SdfLayerHandle& layer) {
    return layer == stage->GetSessionLayer() ? "~session~" : one_line(layer->GetDisplayName());
}

std::string describe_offset(const SdfLayerOffset& offset) {
    if (offset.IsIdentity()) return {};
    return TfStringify(offset.GetOffset()) + ", " + TfStringify(offset.GetScale());
}

// A layer and its sublayers, with those that are muted or missing, which OpenUSD's tree leaves out.
void add_layers(const UsdStageRefPtr& stage, const SdfLayerTreeHandle& tree, std::size_t depth,
                std::vector<LayerRow>& rows) {
    const auto& layer = tree->GetLayer();
    rows.push_back({.layer = name_of(stage, layer), .offset = describe_offset(tree->GetOffset()), .depth = depth});
    auto below = tree->GetChildTrees().begin();
    const auto end = tree->GetChildTrees().end();
    for (const std::string path : layer->GetSubLayerPaths()) {
        const auto identifier = SdfComputeAssetPathRelativeToLayer(layer, path);
        const bool muted = stage->IsLayerMuted(identifier);
        if (!muted && below != end && SdfLayer::Find(identifier) == (*below)->GetLayer()) {
            add_layers(stage, *below++, depth + 1, rows);
            continue;
        }
        rows.push_back({.layer = one_line(SdfLayer::GetDisplayNameFromIdentifier(identifier)),
                        .depth = depth + 1,
                        .state = muted ? LayerRow::State::muted : LayerRow::State::missing});
    }
    for (; below != end; ++below) add_layers(stage, *below, depth + 1, rows);
}

// What a layer says about a prim, apart from its children and properties.
std::string describe_metadata(const SdfPrimSpecHandle& spec) {
    VtDictionary metadata;
    for (const auto& key : spec->ListInfoKeys()) metadata[key.GetString()] = spec->GetInfo(key);
    return describe(VtValue(metadata));
}

std::string describe_value(const SdfPropertySpecHandle& spec) {
    if (const auto relationship = TfDynamic_cast<SdfRelationshipSpecHandle>(spec))
        return describe(relationship->GetInfo(SdfFieldKeys->TargetPaths));
    const auto samples = spec->GetLayer()->GetNumTimeSamplesForPath(spec->GetPath());
    if (samples > 0) return std::to_string(samples) + (samples == 1 ? " time sample" : " time samples");
    if (spec->HasField(SdfFieldKeys->Spline)) return "spline";
    if (!spec->HasDefaultValue()) return {};
    const auto value = spec->GetDefaultValue();
    if (value.IsHolding<SdfValueBlock>()) return "(blocked)";
    return describe(value, spec->GetTypeName().GetScalarType().GetAsToken().GetString());
}

void add_node(const UsdStageRefPtr& stage, const PcpNodeRef& node, std::size_t depth,
              std::vector<CompositionRow>& rows) {
    const auto add = [&](const auto& self, const SdfLayerTreeHandle& tree, std::size_t at,
                         const std::string& arc) -> void {
        const auto& layer = tree->GetLayer();
        rows.push_back({.depth = at,
                        .layer = name_of(stage, layer),
                        .arc = arc,
                        .path = one_line(node.GetPathAtIntroduction().GetString()),
                        .has_opinion = layer->HasSpec(node.GetPath()),
                        .contributes = node.CanContributeSpecs()});
        for (const auto& below : tree->GetChildTrees()) self(self, below, at + 1, "sublayer");
    };
    const auto arc = TfEnum::GetDisplayName(node.GetArcType());
    const auto& layers = node.GetLayerStack();
    // usdview leaves out the session layer, although it is the strongest. It is a layer of every local arc, so it is only
    // shown where it matters.
    const auto says_something = [&](const SdfLayerHandle& layer) { return layer->HasSpec(node.GetPath()); };
    if (const auto& session = layers->GetSessionLayerTree();
        session && std::ranges::any_of(layers->GetSessionLayers(), says_something))
        add(add, session, depth, arc);
    add(add, layers->GetLayerTree(), depth, arc);
    for (const auto& child : node.GetChildrenRange()) add_node(stage, child, depth + 1, rows);
}

} // namespace

MetadataRows read_metadata_rows(const UsdStageRefPtr& stage, const SdfPath& path, Revision revision) {
    MetadataRows result{.revision = revision};
    const auto object = object_at(stage, path);
    if (!object) return result;
    result.object = path;
    auto& rows = result.rows;
    const auto prim = object.As<UsdPrim>();
    rows.push_back({"[object type]", prim ? "Prim" : object.Is<UsdAttribute>() ? "Attribute" : "Relationship"});
    if (prim) {
        const auto schemas = prim.GetAppliedSchemas();
        rows.push_back({"[applied API schemas]", one_line(TfStringJoin(schemas.begin(), schemas.end(), ", "))});
    }
    rows.push_back({"[path]", one_line(path.GetString())});

    auto metadata = object.GetAllMetadata();
    // OpenUSD leaves out what composes the object.
    for (const auto& key : {SdfFieldKeys->References, SdfFieldKeys->Specializes, SdfFieldKeys->Payload,
                            SdfFieldKeys->SubLayers, SdfFieldKeys->Clips})
        if (VtValue value; object.GetMetadata(key, &value)) metadata[key] = value;
    std::vector<MetadataRow> found;
    if (prim && !path.IsAbsoluteRootPath())
        if (const auto inherits = prim.GetInherits().GetAllDirectInherits(); !inherits.empty()) {
            metadata.erase(SdfFieldKeys->InheritPaths);
            found.push_back({"inherits", describe(inherits)});
        }
    for (const auto& [key, value] : metadata) {
        if (key == "clips" && value.IsHolding<VtDictionary>())
            for (const auto& [set, clips] : value.UncheckedGet<VtDictionary>())
                found.push_back({one_line("clips:" + set), describe(clips)});
        else
            found.push_back({one_line(key.GetString()), describe(value)});
    }
    // As in usdview, what people look for most comes first.
    const auto rank = [](const MetadataRow& row) {
        constexpr std::array first{"active", "assetInfo", "kind"};
        return std::pair(std::ranges::find(first, row.name) - first.begin(), std::string_view(row.name));
    };
    std::ranges::sort(found, {}, rank);
    rows.insert(rows.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    return result;
}

LayerRows read_layer_rows(const UsdStageRefPtr& stage, const SdfPath& path, double time, Revision revision) {
    LayerRows result{.revision = revision, .time = time};
    const auto object = object_at(stage, path);
    if (!object) return result;
    result.object = path;
    if (path.IsAbsoluteRootPath()) {
        const ArResolverContextBinder binder(stage->GetPathResolverContext());
        const auto& layers = stage->GetPseudoRoot().GetPrimIndex().GetRootNode().GetLayerStack();
        // usdview leaves out the session layer here too.
        if (const auto& session = layers->GetSessionLayerTree()) add_layers(stage, session, 0, result.rows);
        add_layers(stage, layers->GetLayerTree(), 0, result.rows);
        return result;
    }
    const auto add = [&](const auto& spec, const SdfLayerOffset& offset, std::string value) {
        result.rows.push_back({.layer = name_of(stage, spec->GetLayer()),
                               .offset = describe_offset(offset),
                               .path = one_line(spec->GetPath().GetString()),
                               .value = std::move(value)});
    };
    if (const auto prim = object.As<UsdPrim>()) {
        for (const auto& [spec, offset] : prim.GetPrimStackWithLayerOffsets())
            add(spec, offset, describe_metadata(spec));
        return result;
    }
    const auto property = object.As<UsdProperty>();
    if (const auto attribute = object.As<UsdAttribute>()) result.animated = attribute.ValueMightBeTimeVarying();
    for (const auto& [spec, offset] : property.GetPropertyStackWithLayerOffsets(time))
        add(spec, offset, describe_value(spec));
    return result;
}

CompositionRows read_composition_rows(const UsdStageRefPtr& stage, const SdfPath& path, Revision revision) {
    CompositionRows result{.revision = revision};
    const auto prim = stage && !path.IsEmpty() ? stage->GetPrimAtPath(path.GetAbsoluteRootOrPrimPath()) : UsdPrim();
    if (!prim) return result;
    result.prim = prim.GetPath();
    if (const auto& index = prim.GetPrimIndex(); index.IsValid()) add_node(stage, index.GetRootNode(), 0, result.rows);
    return result;
}

} // namespace kumiusd::workbench
