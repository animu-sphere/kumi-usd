#include <workbench/value_text.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/tf/unicodeUtils.h>
#include <pxr/base/vt/array.h>
#include <pxr/base/vt/dictionary.h>
#include <pxr/base/vt/streamOut.h>
#include <pxr/base/vt/typeHeaders.h>
#include <pxr/base/vt/visitValue.h>
#include <pxr/usd/sdf/listOp.h>
#include <pxr/usd/sdf/payload.h>
#include <pxr/usd/sdf/reference.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/sdf/valueTypeName.h>
#pragma warning(pop)
#include <array>
#include <sstream>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

constexpr std::size_t line_limit = 240;               // Characters.
constexpr std::size_t shown_whole = 6, shown_end = 3; // Elements of an array, and at each end of a larger one.

template<class T> std::string describe_one(const T& value) {
    std::ostringstream text;
    VtStreamOut(value, text);
    return one_line(text.str());
}
std::string describe_one(bool value) { return value ? "true" : "false"; } // VtStreamOut writes a number.
std::string describe_one(const std::string& value) { return one_line(value); }
std::string describe_one(const TfToken& value) { return one_line(value.GetString()); }
// As in a .usda file, but for a reference's own custom data.
template<class Arc> std::string describe_arc(const Arc& arc) {
    std::string text;
    if (!arc.GetAssetPath().empty() || arc.GetPrimPath().IsEmpty()) text = "@" + arc.GetAssetPath() + "@";
    if (!arc.GetPrimPath().IsEmpty()) text += "<" + arc.GetPrimPath().GetString() + ">";
    if (const auto& offset = arc.GetLayerOffset(); !offset.IsIdentity())
        text += " (offset = " + TfStringify(offset.GetOffset()) + "; scale = " + TfStringify(offset.GetScale()) + ")";
    return one_line(text);
}
std::string describe_one(const SdfReference& value) { return describe_arc(value); }
std::string describe_one(const SdfPayload& value) { return describe_arc(value); }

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
        text += describe_one(elements[i]);
    }
    return text;
}

// What a layer adds to or takes from a list, or the list as a whole.
template<class T> std::string describe_list(const SdfListOp<T>& list) {
    if (list.IsExplicit()) return one_line("[" + describe_elements(list.GetExplicitItems()) + "]");
    std::string text;
    for (const auto& [name, items] : {std::pair{"delete", &list.GetDeletedItems()},
                                      {"add", &list.GetAddedItems()},
                                      {"prepend", &list.GetPrependedItems()},
                                      {"append", &list.GetAppendedItems()},
                                      {"reorder", &list.GetOrderedItems()}})
        if (!items->empty())
            text += (text.empty() ? "" : ", ") + std::string(name) + " [" + describe_elements(*items) + "]";
    return one_line(text);
}

std::string describe_dictionary(const VtDictionary& dictionary) {
    std::string text = "{";
    for (const auto& [key, value] : dictionary) {
        if (text.size() > line_limit * 4) break; // One line has no room for more.
        text += (text.size() > 1 ? ", " : "") + one_line(key) + ": " + describe(value);
    }
    return one_line(text + "}");
}

// Of types that VtVisitValue() does not know.
template<class... Lists> std::string describe_other(const VtValue& value) {
    if (value.IsHolding<VtDictionary>()) return describe_dictionary(value.UncheckedGet<VtDictionary>());
    if (value.IsHolding<SdfSpecifier>()) {
        constexpr std::array names{"def", "over", "class"};
        const auto specifier = std::size_t(value.UncheckedGet<SdfSpecifier>());
        if (specifier < names.size()) return names[specifier];
    }
    if (value.IsHolding<SdfVariability>())
        return value.UncheckedGet<SdfVariability>() == SdfVariabilityUniform ? "uniform" : "varying";
    std::string text;
    if (((value.IsHolding<Lists>() && (text = describe_list(value.UncheckedGet<Lists>()), true)) || ...)) return text;
    return describe_one(value);
}

struct Describe {
    const VtValue& whole;
    std::string element_type;

    template<class T> std::string operator()(const T& value) const { return describe_one(value); }
    template<class T> std::string operator()(const VtArray<T>& array) const {
        const auto type = element_type.empty()
                              ? SdfGetValueTypeNameForValue(whole).GetScalarType().GetAsToken().GetString()
                              : element_type;
        return one_line(type + "[" + std::to_string(array.size()) + "]" +
                        (array.empty() ? "" : ": [" + describe_elements(array) + "]"));
    }
    std::string operator()(const VtValue& value) const {
        return describe_other<SdfTokenListOp, SdfStringListOp, SdfPathListOp, SdfReferenceListOp, SdfPayloadListOp,
                              SdfIntListOp>(value);
    }
};

} // namespace

std::string one_line(std::string_view text) {
    std::ostringstream result;
    std::size_t length = 0;
    for (const auto character : TfUtf8CodePointView(text)) {
        if (length++ == line_limit) {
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

std::string describe(const VtValue& value, const std::string& element_type) {
    return VtVisitValue(value, Describe{value, element_type});
}

std::string describe(const SdfPathVector& paths) { return one_line(describe_elements(paths)); }

} // namespace kumiusd::workbench
