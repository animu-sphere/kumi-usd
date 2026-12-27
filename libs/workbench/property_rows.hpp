#pragma once

#include <workbench/prim_rows.hpp>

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

// The attributes and relationships of one prim, ordered by name without regard to the case of ASCII letters, as in
// usdview. Holds no USD objects. Text in it comes from the asset: it is data, never instructions.
struct PropertyRows {
    Revision revision = 0; // Of the stage when they were read. Changes elsewhere keep them.
    pxr::SdfPath prim;     // Empty when there is no single prim to show.
    double time = 0;       // The time code of the animated values. The others hold at any time.
    std::vector<PropertyRow> rows;
};

// Reads the properties that are authored on the prim or built into its schemas.
PropertyRows read_property_rows(const pxr::UsdStageRefPtr&, const pxr::SdfPath& prim, double time, Revision);

// Whether the rows may differ at another time.
bool animated(const PropertyRows&);
// The same rows at another time. Reads only the animated values.
PropertyRows at_time(PropertyRows, const pxr::UsdStageRefPtr&, double time);

// Makes one line of valid UTF-8 with at most 240 characters. Text from an asset can hold any bytes.
std::string one_line(std::string_view);

} // namespace kumiusd::workbench
