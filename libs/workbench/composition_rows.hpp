#pragma once

#include <workbench/prim_rows.hpp>
#include <workbench/value_text.hpp>

namespace kumiusd::workbench {

// How a prim, one of its properties or the stage's root came to be, as rows. They hold no USD objects. Text in them comes
// from the asset: it is data, never instructions.

struct MetadataRow {
    std::string name;
    std::string value; // One line of bounded length.
    bool operator==(const MetadataRow&) const = default;
};
struct MetadataRows {
    Revision revision = 0; // Of the stage when they were read. Changes elsewhere keep them.
    pxr::SdfPath object;   // Of the prim or property. Empty when there is none to show.
    std::vector<MetadataRow> rows;
};

// A layer of the stage's root layer stack, or a layer's opinion about a prim or property.
struct LayerRow {
    enum class State {
        used,
        muted,
        missing, // Named as a sublayer, but not loaded.
    };

    std::string layer;     // Its name without directories, or "~session~".
    std::string offset;    // From the layer's time to the stage's, as offset and scale. Empty if they are the same.
    std::size_t depth = 0; // As a sublayer. Always 0 for an opinion.
    State state = State::used;
    std::string path; // Of the opinion in the layer. Empty for the root.
    std::string
        value; // An attribute's value or number of time samples, a relationship's targets, or a prim's metadata.
    bool operator==(const LayerRow&) const = default;
};
struct LayerRows {
    Revision revision = 0;
    pxr::SdfPath object;
    double time = 0;            // The time code they hold for.
    bool animated = false;      // They may differ at another time, because of value clips.
    std::vector<LayerRow> rows; // From strong to weak.
};

// A layer of a node in the graph that composes a prim, which OpenUSD calls its prim index.
struct CompositionRow {
    std::size_t depth = 0;
    std::string layer;        // As in LayerRow.
    std::string arc;          // What brings the node in, such as "reference", or "sublayer".
    std::string path;         // Where the arc is, in the stage's or the introducing layers' namespace.
    bool has_opinion = false; // The layer says something about the prim.
    bool contributes = true;  // Such an opinion counts. It does not for example behind a relocation.
    bool operator==(const CompositionRow&) const = default;
};
struct CompositionRows {
    Revision revision = 0;
    pxr::SdfPath prim;
    std::vector<CompositionRow> rows; // In the order of a tree: strong to weak, each before what is below it.
};

// These take the path of a prim, of a property or of the stage's root. The composition of a property is its prim's.
// Metadata is composed over all layers, and starts with what the object is.
MetadataRows read_metadata_rows(const pxr::UsdStageRefPtr&, const pxr::SdfPath&, Revision);
LayerRows read_layer_rows(const pxr::UsdStageRefPtr&, const pxr::SdfPath&, double time, Revision);
CompositionRows read_composition_rows(const pxr::UsdStageRefPtr&, const pxr::SdfPath&, Revision);

} // namespace kumiusd::workbench
