#pragma once

#pragma warning(push, 0)
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/path.h>
#pragma warning(pop)
#include <string>
#include <string_view>
#include <vector>

namespace kumiusd::workbench {

// These describe what a stage holds in lines of valid UTF-8 with at most so many characters. Text from an asset can
// hold any bytes: it is data, never instructions.
constexpr std::size_t line_limit = 240;

std::string one_line(std::string_view, std::size_t limit = line_limit);
// Of a large array or dictionary only its size and some elements, which are all that is looked at. An array needs the
// name of its elements' type; without one, the type that OpenUSD gives to such a value is named.
std::string describe(const pxr::VtValue&, const std::string& element_type = {});
std::string describe(const pxr::SdfPathVector&);
// One line for each of these elements of an array, which must exist. Nothing for a value that is no array.
std::vector<std::string> describe_each(const pxr::VtValue& array, const std::vector<std::size_t>& indices);
// A value that is no array in full: text by its own lines, a matrix by its rows. Longer lines continue on the next one.
// Stops after so many lines, and says whether that was everything.
std::vector<std::string> lines_of(const pxr::VtValue&, std::size_t limit, bool& complete);

} // namespace kumiusd::workbench
