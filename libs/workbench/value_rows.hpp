#pragma once

#include <workbench/property_rows.hpp>
#include <cstdint>
#include <optional>
#include <string_view>

namespace kumiusd::workbench {

// Which elements of an array to list, by Python's rules as in usdview: negative positions count from the end, and a
// negative step goes backwards.
struct ValueSlice {
    std::optional<std::int64_t> start, stop;
    std::int64_t step = 1; // Not zero.
    bool operator==(const ValueSlice&) const = default;
};

// Reads "start:stop:step", of which any part can be left out. A single number is where to stop. Nothing if it is not one.
std::optional<ValueSlice> parse_slice(std::string_view);
// The same form. Empty for the whole array.
std::string describe(const ValueSlice&);

struct ValueRow {
    std::string index; // Of an element or target. Empty for a line of a single value.
    std::string value; // One line of bounded length.
    bool operator==(const ValueRow&) const = default;
};

struct KnotRow {
    std::string time;
    std::string value;         // With the value just before it, if that differs.
    std::string interpolation; // Up to the next knot.
    std::string before, after; // The tangents, where the curve uses them.
    bool operator==(const KnotRow&) const = default;
};

// The value of one attribute at a time, or the targets of one relationship. Holds no USD objects. Text in it comes from
// the asset: it is data, never instructions.
struct ValueRows {
    // There are no more rows than this, also of a longer value.
    static constexpr std::size_t row_limit = 5000;
    static constexpr std::size_t curve_samples = 401;

    enum class Kind {
        none, // No property is selected.
        single,
        array,
        targets,
        spline,
    };

    Revision revision = 0; // Of the stage when it was read. Changes elsewhere keep it.
    pxr::SdfPath object;   // The property. Empty if there is none.
    double time = 0;
    bool animated = false; // It may differ at another time. A spline is shown for all times at once.
    Kind kind = Kind::none;
    std::string type;                                    // Of the attribute, such as "int[]".
    PropertyRow::State state = PropertyRow::State::none; // Of an attribute's value.
    std::size_t size = 0;                                // Elements, targets or knots in all.
    std::size_t chosen = 0;                              // Those in the slice.
    bool complete = true;                                // The rows have everything that was chosen.
    std::vector<ValueRow> rows;                          // Not for a spline, which has knots.
    std::vector<KnotRow> knots;                          // By time, without those that loops repeat.
    std::string extrapolation;                           // Of a spline, before and after its knots.
    double curve_start = 0, curve_end = 0;               // The stage's time range, or else that of the knots.
    std::vector<std::optional<double>> curve;            // Values at even steps over that range. Empty without one.
};

// Takes the path of a property. The slice only matters to an array.
ValueRows read_value_rows(const pxr::UsdStageRefPtr&, const pxr::SdfPath&, const ValueSlice&, double time, Revision);

} // namespace kumiusd::workbench
