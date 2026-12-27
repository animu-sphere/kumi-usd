#include <workbench/value_rows.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/ts/spline.h>
#include <pxr/usd/sdf/valueTypeName.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/relationship.h>
#pragma warning(pop)
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

struct Range {
    std::int64_t first = 0;
    std::size_t count = 0;
};

// What the slice chooses from so many elements.
Range choose(const ValueSlice& slice, std::size_t elements) {
    const auto size = std::int64_t(elements);
    const bool forward = slice.step > 0;
    // Where a position lies, moved to just outside the array at most.
    const auto place = [&](std::int64_t position) {
        if (position < 0) position = position < -size ? -1 : position + size;
        return forward ? std::clamp<std::int64_t>(position, 0, size) : std::clamp<std::int64_t>(position, -1, size - 1);
    };
    const auto start = slice.start ? place(*slice.start) : forward ? 0 : size - 1;
    const auto stop = slice.stop ? place(*slice.stop) : forward ? size : -1;
    const auto distance = forward ? stop - start : start - stop;
    if (distance <= 0) return {};
    // Unsigned, because the smallest step has no positive counterpart.
    const auto step = forward ? std::uint64_t(slice.step) : std::uint64_t(0) - std::uint64_t(slice.step);
    return {start, std::size_t((std::uint64_t(distance) - 1) / step + 1)};
}

std::string describe_mode(TsInterpMode mode) {
    constexpr std::array names{"none", "held", "linear", "curve"};
    return std::size_t(mode) < names.size() ? names[std::size_t(mode)] : "";
}

std::string describe_extrapolation(const TsExtrapolation& extrapolation) {
    switch (extrapolation.mode) {
        case TsExtrapValueBlock:
            return "none";
        case TsExtrapHeld:
            return "held";
        case TsExtrapLinear:
            return "linear";
        case TsExtrapSloped:
            return "slope " + TfStringify(extrapolation.slope);
        case TsExtrapLoopRepeat:
            return "repeats";
        case TsExtrapLoopReset:
            return "resets";
        case TsExtrapLoopOscillate:
            return "oscillates";
        default:
            return "";
    }
}

std::string describe_tangent(TsTime width, const VtValue& slope, TsCurveType curve) {
    // The curve type decides the width of a Hermite tangent.
    return (curve == TsCurveTypeBezier ? "width " + TfStringify(width) + ", " : "") + "slope " + describe(slope);
}

void read_spline(const UsdAttribute& attribute, ValueRows& result) {
    const auto spline = attribute.GetSpline();
    const auto knots = spline.GetKnots();
    result.size = result.chosen = knots.size();
    result.complete = knots.size() <= ValueRows::row_limit;
    result.extrapolation = describe_extrapolation(spline.GetPreExtrapolation()) + " before, " +
                           describe_extrapolation(spline.GetPostExtrapolation()) + " after";
    bool curved = false; // Up to this knot.
    for (const auto& knot : knots) {
        if (result.knots.size() == ValueRows::row_limit) break;
        VtValue value, before, slope;
        knot.GetValue(&value);
        KnotRow row{.time = TfStringify(knot.GetTime()),
                    .value = describe(value),
                    .interpolation = describe_mode(knot.GetNextInterpolation())};
        if (knot.IsDualValued() && knot.GetPreValue(&before)) row.value = describe(before) + " to " + row.value;
        if (curved && knot.GetPreTanSlope(&slope))
            row.before = describe_tangent(knot.GetPreTanWidth(), slope, spline.GetCurveType());
        curved = knot.GetNextInterpolation() == TsInterpCurve;
        if (curved && knot.GetPostTanSlope(&slope))
            row.after = describe_tangent(knot.GetPostTanWidth(), slope, spline.GetCurveType());
        result.knots.push_back(std::move(row));
    }

    const auto stage = attribute.GetStage();
    result.curve_start = stage->GetStartTimeCode();
    result.curve_end = stage->GetEndTimeCode();
    if (!(result.curve_end > result.curve_start) && !knots.empty()) {
        result.curve_start = knots.begin()->GetTime();
        result.curve_end = knots.rbegin()->GetTime();
    }
    const auto length = result.curve_end - result.curve_start;
    if (!(length > 0) || !std::isfinite(length)) return;
    for (std::size_t i = 0; i < ValueRows::curve_samples; ++i) {
        const auto time = result.curve_start + length * double(i) / double(ValueRows::curve_samples - 1);
        std::optional<double> sample;
        if (VtValue value; attribute.Get(&value, time))
            if (value.Cast<double>().IsHolding<double>() && std::isfinite(value.UncheckedGet<double>()))
                sample = value.UncheckedGet<double>();
        result.curve.push_back(sample);
    }
}

void read_attribute(const UsdAttribute& attribute, const ValueSlice& slice, double time, ValueRows& result) {
    const auto type = attribute.GetTypeName();
    result.kind = type.IsArray() ? ValueRows::Kind::array : ValueRows::Kind::single;
    result.type = one_line(type.GetAsToken().GetString());
    if (attribute.HasSpline()) {
        result.kind = ValueRows::Kind::spline;
        result.state = PropertyRow::State::value;
        return read_spline(attribute, result);
    }
    result.animated = attribute.ValueMightBeTimeVarying();
    VtValue value;
    if (!attribute.Get(&value, time)) {
        if (attribute.GetResolveInfo(time).ValueIsBlocked()) result.state = PropertyRow::State::blocked;
        return;
    }
    result.state = PropertyRow::State::value;
    if (result.kind == ValueRows::Kind::single) {
        for (auto& line : lines_of(value, ValueRows::row_limit, result.complete))
            result.rows.push_back({.value = std::move(line)});
        result.size = result.chosen = 1;
        return;
    }
    result.size = value.GetArraySize();
    const auto [first, count] = choose(slice, result.size);
    result.chosen = count;
    result.complete = count <= ValueRows::row_limit;
    std::vector<std::size_t> indices;
    for (std::size_t i = 0; i < std::min(count, ValueRows::row_limit); ++i)
        indices.push_back(std::size_t(first + std::int64_t(i) * slice.step));
    auto elements = describe_each(value, indices);
    for (std::size_t i = 0; i < elements.size(); ++i)
        result.rows.push_back({std::to_string(indices[i]), std::move(elements[i])});
}

} // namespace

std::optional<ValueSlice> parse_slice(std::string_view text) {
    std::vector<std::optional<std::int64_t>> parts;
    for (;;) {
        const auto end = text.find(':');
        const auto part = TfStringTrim(std::string(text.substr(0, end)));
        std::optional<std::int64_t> number;
        if (!part.empty()) {
            std::int64_t value = 0;
            const auto* const last = part.data() + part.size();
            const bool plus = part.size() > 1 && part[0] == '+' && part[1] != '-'; // Which from_chars does not take.
            const auto [stopped, error] = std::from_chars(part.data() + plus, last, value);
            if (error != std::errc() || stopped != last) return std::nullopt;
            number = value;
        }
        parts.push_back(number);
        if (end == std::string_view::npos) break;
        text.remove_prefix(end + 1);
    }
    if (parts.size() > 3 || (parts.size() == 3 && parts[2] == 0)) return std::nullopt;
    if (parts.size() == 1) return ValueSlice{.stop = parts[0]};
    return ValueSlice{parts[0], parts[1], parts.size() == 3 ? parts[2].value_or(1) : 1};
}

std::string describe(const ValueSlice& slice) {
    if (slice == ValueSlice{}) return {};
    const auto part = [](const auto& number) { return number ? std::to_string(*number) : std::string(); };
    return part(slice.start) + ":" + part(slice.stop) + (slice.step == 1 ? "" : ":" + std::to_string(slice.step));
}

ValueRows read_value_rows(const UsdStageRefPtr& stage, const SdfPath& path, const ValueSlice& slice, double time,
                          Revision revision) {
    ValueRows result{.revision = revision, .time = time};
    const auto property = stage && path.IsPrimPropertyPath() ? stage->GetPropertyAtPath(path) : UsdProperty();
    if (!property) return result;
    result.object = path;
    if (const auto attribute = property.As<UsdAttribute>()) {
        read_attribute(attribute, slice, time, result);
        return result;
    }
    result.kind = ValueRows::Kind::targets;
    SdfPathVector targets;
    property.As<UsdRelationship>().GetTargets(&targets);
    result.size = result.chosen = targets.size();
    result.complete = targets.size() <= ValueRows::row_limit;
    for (std::size_t i = 0; i < std::min(targets.size(), ValueRows::row_limit); ++i)
        result.rows.push_back({std::to_string(i), one_line(targets[i].GetString())});
    return result;
}

} // namespace kumiusd::workbench
