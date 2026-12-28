#pragma once

#include <workbench/prim_rows.hpp>
#include <workbench/value_text.hpp>

namespace kumiusd::workbench {

struct PropertyRow {
    enum class State {
        value,
        none,    // No value is authored, and the schema gives none.
        blocked, // An opinion says that there is no value.
    };

    std::string name;
    bool relationship = false; // Otherwise an attribute.
    bool animated = false;     // The value may depend on the time.
    State state = State::none; // Of an attribute's value.
    // One line of bounded length, so of a large array only its size and some elements.
    std::string value;
    // What the relationship targets or the attribute is connected to, in the same form. Empty without any.
    std::string targets;
    bool operator==(const PropertyRow&) const = default;
};

// A variant set of a prim, or a selection for a set that it does not have.
struct VariantSetRow {
    std::string name;
    std::vector<std::string> variants; // Ordered by name. Empty if the prim does not have the set.
    std::string selection;             // Empty for none. May be missing among the variants.
    bool in_session = false;           // The session layer selects it, over what other layers say.
    bool operator==(const VariantSetRow&) const = default;
};

// The variant sets, attributes and relationships of one prim. The latter two are ordered by name without regard to the
// case of ASCII letters, as in usdview. Holds no USD objects. Text in it comes from the asset: it is data, never
// instructions.
struct PropertyRows {
    Revision revision = 0; // Of the stage when they were read. Changes elsewhere keep them.
    pxr::SdfPath prim;     // Empty when there is no single prim to show.
    double time = 0;       // The time code of the animated values. The others hold at any time.
    std::vector<VariantSetRow> variant_sets;
    bool in_instance = false; // So it cannot be edited.
    std::vector<PropertyRow> rows;
    std::size_t total = 0; // Properties of the prim, of which the rows can be a part.
};

// Reads the variant sets, and the properties that are authored on the prim or built into its schemas.
// Reads the values of only so many of them, starting with the one at `first`.
PropertyRows read_property_rows(const pxr::UsdStageRefPtr&, const pxr::SdfPath& prim, double time, Revision,
                                std::size_t first = 0, std::size_t count = std::size_t(-1));

// Whether the rows may differ at another time.
bool animated(const PropertyRows&);
// The same rows at another time. Reads only the animated values.
PropertyRows at_time(PropertyRows, const pxr::UsdStageRefPtr&, double time);

} // namespace kumiusd::workbench
