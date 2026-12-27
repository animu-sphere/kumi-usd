#pragma once

#include <usd/opened_stage.hpp>
#include <workbench/prim_rows.hpp>
#include <workbench/property_rows.hpp>
#pragma warning(push, 0)
#include <pxr/usd/sdf/path.h>
#pragma warning(pop)
#include <memory>
#include <optional>
#include <string_view>
#include <variant>
#include <vector>

namespace kumiusd::workbench {

// ---- Commands ----------------------------------------------------------------------------------------------------

// What a command needs permission for.
enum class Kind { view_state, external_access };

struct OpenStage {
    static constexpr std::string_view id = "stage.open";
    static constexpr Kind kind = Kind::external_access;
    std::string path; // UTF-8.
};
// Replaces the selection. An empty list clears it. Expands the ancestors of the selected prims in the prim tree.
struct SelectPrims {
    static constexpr std::string_view id = "selection.set";
    static constexpr Kind kind = Kind::view_state;
    pxr::SdfPathVector paths;
};
// Shows or hides the children of a prim in the prim tree. While searching, this applies to that search only.
struct ExpandPrim {
    static constexpr std::string_view id = "prims.expand";
    static constexpr Kind kind = Kind::view_state;
    pxr::SdfPath path;
    bool expanded = true;
};
// Limits the prim tree to the prims whose name contains the text, with their ancestors. An empty text ends the search.
struct SearchPrims {
    static constexpr std::string_view id = "prims.search";
    static constexpr Kind kind = Kind::view_state;
    std::string text; // UTF-8.
};
struct SetTime {
    static constexpr std::string_view id = "time.set";
    static constexpr Kind kind = Kind::view_state;
    double time = 0; // In the stage's time codes. May lie outside its range, as in USD.
};
struct SetPlaying {
    static constexpr std::string_view id = "playback.set";
    static constexpr Kind kind = Kind::view_state;
    bool playing = false;
};
using Command = std::variant<OpenStage, SelectPrims, ExpandPrim, SearchPrims, SetTime, SetPlaying>;

std::string_view id(const Command&);
Kind kind(const Command&);

struct Request {
    Command command;
    // The revision that the caller based its decision on, if that matters. Refused when the stage has moved on.
    std::optional<Revision> revision = {};
};

enum class Outcome {
    succeeded,
    failed,  // It ran but could not complete. The state is as before.
    refused, // Nothing ran.
};

struct Result {
    Outcome outcome;
    std::vector<usd::Diagnostic> diagnostics; // Never empty unless it succeeded.
    Revision revision;                        // After the command.
};

// ---- State -------------------------------------------------------------------------------------------------------

// The application's state: one stage session at a time, changed only by commands and by the passing of time. Knows no
// UI, window or GPU. Use it from one thread, the one that also edits and renders the stage.
class Workbench {
public:
    Result execute(const Request&);

    // Settles what changed on the stage since the last call into at most one new revision, and forgets selected
    // and expanded prims that no longer exist. Call once in each frame; execute() also does it first.
    void settle();
    // What settling had to change by itself, for the user to see.
    std::vector<usd::Diagnostic> take_diagnostics() { return std::exchange(diagnostics_, {}); }

    // Moves the time forward while the stage animates, repeating its range.
    void advance(double seconds);
    // Whether time passes: the stage plays and has a time range.
    bool animating() const;

    Revision revision() const { return revision_; }
    // Null before the first stage is opened. For reading and rendering; people's changes go through commands.
    pxr::UsdStageRefPtr stage() const { return session_.opened ? session_.opened->stage() : nullptr; }
    const pxr::SdfPathVector& selection() const { return session_.selection; } // Without duplicates.
    // The rows of the prim tree. Read again only when the stage, the expanded prims or the search changed, which gives
    // a new object. Changes that are not settled yet are left out.
    std::shared_ptr<const PrimRows> prim_rows() const;
    // The properties of the selected prim, without rows unless exactly one is selected, as in usdview. Gives a new object
    // only when the stage, the selection or, for a prim with animated values, the time changed. Call settle() first.
    std::shared_ptr<const PropertyRows> property_rows() const;
    double time() const { return session_.time; }
    bool playing() const { return session_.playing; }

private:
    struct Session {
        std::unique_ptr<usd::OpenedStage> opened;
        pxr::SdfPathVector selection;
        PrimBrowsing browsing;
        double time = 0;
        bool playing = false;
    };

    Result run(const OpenStage&);
    Result run(const SelectPrims&);
    Result run(const ExpandPrim&);
    Result run(const SearchPrims&);
    Result run(const SetTime&);
    Result run(const SetPlaying&);
    bool has_prim(const pxr::SdfPath&) const;
    Result succeeded(std::vector<usd::Diagnostic> = {}) const;
    Result refused(std::string reason) const;

    Session session_;
    Revision revision_ = 0;
    mutable std::shared_ptr<const PrimRows> prim_rows_;         // Null when they must be read again.
    mutable std::shared_ptr<const PropertyRows> property_rows_; // Also.
    std::vector<usd::Diagnostic> diagnostics_;
};

} // namespace kumiusd::workbench
