#pragma once

#pragma warning(push, 0)
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kumiusd::workbench {

// Identifies a state of the open stage. It only increases, also when another stage is opened, so a revision names
// both the stage and its content. 0 means that no stage has been opened.
using Revision = std::uint64_t;

// How a person looks at the prim tree.
struct PrimBrowsing {
    pxr::SdfPathSet expanded{pxr::SdfPath::AbsoluteRootPath()};
    std::string search;        // Empty to browse.
    pxr::SdfPathSet collapsed; // While searching, whose results start out expanded.
};

struct PrimRow {
    pxr::SdfPath path;
    std::size_t depth = 1; // 1 for the stage's root, which is the first row.
    bool active = true;
    bool branch = false; // Has children to show. They follow it if it is expanded.
    bool expanded = false;
    bool unloaded = false; // Has a payload that is not loaded, so more may be in it.
    bool operator==(const PrimRow&) const = default;
};

// The rows of the prim tree in display order. Holds no USD objects.
struct PrimRows {
    // A search stops here, so that a short text does not list a whole large stage.
    static constexpr std::size_t match_limit = 1000;

    Revision revision = 0; // Of the stage when they were read. Later changes that leave them as they are keep them.
    std::string search;
    std::vector<PrimRow> rows;
    std::size_t matches = 0; // Prims whose name contains the search; 0 while browsing.
    bool complete = true;    // False when there are more matches than the limit.

    // Whether they show the same, whatever they were read from.
    bool operator==(const PrimRows& other) const {
        return search == other.search && rows == other.rows && matches == other.matches && complete == other.complete;
    }
};

// Reads the stage's root and the prims that usdview shows by default: also inactive ones and those in instances, but no undefined or
// abstract ones and no prototypes. Browsing reads only the children of expanded prims. A search visits the stage, and
// lists the prims whose name contains the text, ignoring the case of ASCII letters, with their ancestors.
PrimRows read_prim_rows(const pxr::UsdStageRefPtr&, const PrimBrowsing&, Revision);

} // namespace kumiusd::workbench
