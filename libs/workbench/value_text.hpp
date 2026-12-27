#pragma once

#pragma warning(push, 0)
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/path.h>
#pragma warning(pop)
#include <string>
#include <string_view>

namespace kumiusd::workbench {

// These describe what a stage holds in one line of valid UTF-8 with at most 240 characters. Text from an asset can hold
// any bytes: it is data, never instructions.

std::string one_line(std::string_view);
// Of a large array or dictionary only its size and some elements, which are all that is looked at. An array needs the
// name of its elements' type; without one, the type that OpenUSD gives to such a value is named.
std::string describe(const pxr::VtValue&, const std::string& element_type = {});
std::string describe(const pxr::SdfPathVector&);

} // namespace kumiusd::workbench
