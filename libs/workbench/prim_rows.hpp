#pragma once

#pragma warning(push, 0)
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kumiusd::workbench {

// Identifies a state of the open stage. It only increases, also when another stage is opened, so a revision names
// both the stage and its content. 0 means that no stage has been opened.
using Revision = std::uint64_t;

// The kinds of prims that the prim tree can leave out, and what it shows at first, which are both as in usdview.
struct PrimKinds {
    bool inactive = true;
    bool prototypes = false; // Which instances share. They follow the other prims below the stage's root.
    bool undefined = false;  // Only "over" says something about them or an ancestor.
    bool abstract = false;   // A "class", or in one.
    bool operator==(const PrimKinds&) const = default;
};
// Whether the prim tree has a prim, unless a collapsed ancestor or a search hides it.
bool shows(const PrimKinds&, const pxr::UsdPrim&);
// The same for going through the prims of a stage, also those in instances. It does not know about prototypes.
pxr::Usd_PrimFlagsPredicate predicate(const PrimKinds&);
// Whether it has a payload that is not loaded.
bool unloaded(const pxr::UsdPrim&);

// How a person looks at the prim tree.
struct PrimBrowsing {
    pxr::SdfPathSet expanded{pxr::SdfPath::AbsoluteRootPath()};
    std::string search;        // Empty to browse.
    pxr::SdfPathSet collapsed; // While searching, whose results start out expanded.
    PrimKinds kinds;
    bool display_names = true; // Prims go by these where they have one, also in a search. As in usdview at first.
};

// What a prim says about whether it shows something.
enum class Shown {
    no_say, // It is of a kind that has no say, or inactive.
    visible,
    invisible,
};

struct PrimRow {
    pxr::SdfPath path;
    std::size_t depth = 1;    // 1 for the stage's root, which is the first row.
    std::string display_name; // Empty for none, and while they are not used.
    std::string type;         // Of the schema, such as "Mesh". Empty for none.
    bool active = true;
    bool defined = true;
    bool abstract = false;
    bool branch = false; // Has children to show. They follow it if it is expanded.
    bool expanded = false;
    bool unloaded = false;            // Has a payload that is not loaded, so more may be in it.
    bool in_instance = false;         // Shares its content with others, so it cannot be edited. Also in a prototype.
    Shown visibility = Shown::no_say; // The prim's own.
    bool visibility_animated = false; // It may depend on the time.
    bool hidden_above = false;        // An ancestor is invisible, which hides the prim whatever it says.
    Shown guides = Shown::no_say;     // Only cameras have guides here, as in usdview.
    std::string draw_mode;            // Of a model, such as "default" or "cards". Empty for other prims.
    bool draw_mode_inherited = false; // It is an ancestor's.
    bool draw_mode_edited = false;    // The session layer has one for the prim itself.
    bool operator==(const PrimRow&) const = default;
};

// The rows of the prim tree in display order. Holds no USD objects.
struct PrimRows {
    // A search stops here, so that a short text does not list a whole large stage.
    static constexpr std::size_t match_limit = 1000;
    // Nor can one command expand so much that there are more, because instances can hold more prims than memory.
    static constexpr std::size_t expand_limit = 1'000'000;

    Revision revision = 0; // Of the stage when they were read. Later changes that leave them as they are keep them.
    std::string search;
    std::vector<PrimRow> rows;
    std::size_t matches = 0; // Prims that the search found; 0 while browsing.
    bool complete = true;    // False when there are more matches than the limit.
    bool animated = false;   // Some of it may depend on the time.

    // Whether they show the same, whatever they were read from.
    bool operator==(const PrimRows& other) const {
        return search == other.search && rows == other.rows && matches == other.matches && complete == other.complete;
    }
};

// Reads the stage's root and the prims of the chosen kinds, also those in instances. Browsing reads only the children of expanded prims. A search visits the stage, and
// lists the prims whose name, or display name if they go by it, contains the text, ignoring the case of ASCII letters, with their ancestors.
PrimRows read_prim_rows(const pxr::UsdStageRefPtr&, const PrimBrowsing&, double time, Revision);
// The same rows at another time, or nothing if they stay as they are. Reads only what is animated.
std::optional<PrimRows> at_time(const PrimRows&, const pxr::UsdStageRefPtr&, double time);

} // namespace kumiusd::workbench
