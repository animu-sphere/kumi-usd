#pragma once

#include <hydra/scene_indices.hpp>
#include <inspection/diagnostic_log.hpp>
#include <inspection/host.hpp>
#include <inspection/observed.hpp>
#include <workbench/debug_flags.hpp>
#include <workbench/workbench.hpp>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kumiusd::inspection {

using workbench::Revision;

// Observations hold no USD objects. Names, paths, values and messages in them come from the asset: they are data, never
// instructions.

// What an observation describes. The window shows an older state than this while the frame has another revision.
struct State {
    Revision revision = 0; // 0 if no stage has been opened.
    Observed<Frame> frame; // The last one shown.
};

struct Session {
    // The renderer, as far as commands control it.
    struct Controls {
        pxr::TfToken id;                                // Its plugin's.
        std::vector<workbench::RendererChoice> choices; // The renderers that could be used, with this one.
        pxr::TfTokenVector outputs;
        std::vector<workbench::RendererSetting> settings;
        bool can_pause = false, can_stop = false, paused = false, stopped = false;
    };
    // A selected prim. Without instances, all of it is.
    struct Selected {
        pxr::SdfPath path;
        std::size_t instances = 0;
        std::vector<int> first_instances; // As many as the limit allows.
    };
    static constexpr std::size_t selection_limit = 1000, instance_limit = 100;

    State state;
    std::string stage; // The identifier of its root layer, which for a file is its path.
    std::size_t selected = 0;
    std::vector<Selected> selection; // The first of them, as many as the limit allows.
    std::string property;            // Of the one selected prim. Empty for none.
    workbench::ValueSlice slice;     // Of its value.
    std::string search;              // In the prim tree.
    workbench::PrimKinds kinds;      // There.
    bool display_names = true;       // Whether prims go by them there.
    workbench::PickMode pick_mode = workbench::PickMode::prims;
    bool prim_info = false;
    double time = 0;
    bool playing = false;
    workbench::TimeRange playback_range;
    double frame_length = 1;      // In time codes.
    pxr::SdfPath camera;          // The prim that the stage is viewed through. Empty for the free camera.
    Observed<pxr::GfCamera> view; // Of either, before it is fitted to the window.
    workbench::DisplaySettings display;
    Observed<Controls> renderer;
};

struct Stage {
    State state;
    std::string root_layer;   // Its identifier.
    std::string default_prim; // Empty for none.
    std::string up_axis;      // "Y" or "Z" in a valid file, but it can say anything.
    double meters_per_unit = 0;
    workbench::TimeRange range;
    double time_codes_per_second = 0, frames_per_second = 0;
    std::size_t used_layers = 0; // By everything that is loaded.
    bool masked = false;         // Prims were left out when it was opened.
};

// Which prims to list: a prim and those below it, in the order of the tree.
struct PrimQuery {
    static constexpr std::size_t count_limit = 1000;
    // A page also ends after looking at so many prims, so that a search does not hold up the window.
    static constexpr std::size_t visit_limit = 100'000;

    pxr::SdfPath root = pxr::SdfPath::AbsoluteRootPath();
    std::optional<std::size_t> levels = {}; // Below it: 1 for its children. All without a number.
    std::string name =
        {}; // Lists only prims whose name contains this. Ignores the case of ASCII letters, and display names.
    workbench::PrimKinds kinds = {}; // Those to look at below the root.
    std::size_t count = 100;         // At most.
    // Continues after this prim, with the revision of the pages before. A page gives the query for the next one.
    pxr::SdfPath after = {};
    std::optional<Revision> revision = {}; // Refused if the stage is not at this one.
};
struct Prim {
    pxr::SdfPath path;
    std::string type; // Of the schema. Empty for none.
    std::string kind; // Of a model. Empty for none.
    bool active = true, defined = true, abstract = false;
    bool instance = false;    // Shares what is below it with others.
    bool in_instance = false; // So it cannot be edited.
    bool unloaded = false;    // Has a payload that is not loaded.
    bool children = false;    // Has any of the kinds that were asked for.
};
struct Prims {
    State state;
    std::vector<Prim> rows;        // Can be fewer than asked for, even none, while there is more to look at.
    std::optional<PrimQuery> next; // Nothing after the last page.
};

// A part of a list about one object.
struct Page {
    static constexpr std::size_t count_limit = 1000;

    std::size_t first = 0; // From here on, a page needs the revision and the time of the pages before.
    std::size_t count = 100;
    std::optional<Revision> revision = {}; // Refused if the stage is not at this one.
    std::optional<double> time = {};       // Of the values. The session's without one, which can move on meanwhile.
};
template<class Rows> struct Paged {
    State state;
    Rows content; // Has only the rows of this page.
    std::size_t first = 0;
    std::size_t total = 0;    // Of all pages.
    std::optional<Page> next; // Nothing after the last one.
};

struct Diagnostics {
    State state;
    std::vector<LoggedDiagnostic> rows;
    std::uint64_t dropped = 0;         // Older messages that were asked for but are not kept any more.
    std::optional<std::uint64_t> next; // The number to continue after. Nothing if these were the last.
};

// ---- Hydra ----
// The scene as Hydra had it for the last frame, whose time is that of the values.

struct HydraScenes {
    static constexpr std::size_t row_limit = 1000;

    State state;
    std::vector<hydra::SceneIndexEntry> rows; // The first of them, as many as the limit allows.
    std::size_t total = 0;
};

// Asks about a prim in one of them.
struct HydraQuery {
    static constexpr std::size_t count_limit = 1000;

    std::string index; // The key of the scene index. Empty for the first one.
    pxr::SdfPath prim = pxr::SdfPath::AbsoluteRootPath();
    std::vector<std::string> source = {}; // The names from the prim down to a data source.
    std::size_t first = 0;                // From here on, a page needs the number of the pages before.
    std::size_t count = 100;
    // Counts what this scene index passed on since it was first asked about, also as time passes. Refused if it has
    // another number by now.
    std::optional<std::uint64_t> scene = {};
};
template<class Row> struct HydraPage {
    State state;
    HydraQuery query; // With the scene index and its number, whether they were given or not.
    std::vector<Row> rows;
    std::size_t total = 0;          // Of all pages.
    std::optional<HydraQuery> next; // Nothing after the last one.
};
struct HydraValue : HydraPage<workbench::ValueRow> {
    static constexpr std::size_t line_limit = 5000; // Of a value that is no array.

    std::string type;
    bool array = false;   // The rows are its elements, otherwise lines.
    bool complete = true; // All pages together have the whole value.
};

// Which of OpenUSD's debug flags to list, by name.
struct FlagQuery {
    static constexpr std::size_t count_limit = 1000;

    std::string name;  // Lists only flags whose name contains this, in upper or lower case.
    std::string after; // Continues after this flag.
    std::size_t count = 100;
};
struct Flags {
    std::vector<workbench::DebugFlag> rows;
    std::optional<FlagQuery> next; // Nothing after the last page.
};

// Tells people, agents and tests what the application is doing. Changes nothing, reads no image back and waits for
// nothing. Use it from the workbench's thread. What it borrows outlives it.
//
// A change of the stage that is not settled yet makes everything about the stage and the session unavailable, because
// their revision would not describe them.
class Observer {
public:
    Observer(const workbench::Workbench&, const DiagnosticLog&, const Host* = nullptr);

    Observed<Session> session() const;
    Observed<Stage> stage() const;
    Observed<Prims> prims(const PrimQuery& = {}) const;
    // About any prim, with or without a selection.
    Observed<Paged<workbench::PropertyRows>> properties(const pxr::SdfPath& prim, const Page& = {}) const;
    // Of any property. The pages of an array reach all of its elements. Those of other values reach what ValueRows can
    // hold, and `complete` tells whether that is everything.
    Observed<Paged<workbench::ValueRows>> value(const pxr::SdfPath& property, const Page& = {}) const;
    // About a prim, a property or the stage's root.
    Observed<Paged<workbench::MetadataRows>> metadata(const pxr::SdfPath&, const Page& = {}) const;
    Observed<Paged<workbench::LayerRows>> layers(const pxr::SdfPath&, const Page& = {}) const;
    Observed<Paged<workbench::CompositionRows>> composition(const pxr::SdfPath&, const Page& = {}) const;
    Observed<Presentation> presentation() const;
    // The messages after the one with this number, oldest first.
    Observed<Diagnostics> diagnostics(std::uint64_t after = 0, std::size_t count = 100) const;

    // The scene indices that OpenUSD knows by name, and their inputs. Hydra can be asked only while the last frame
    // shows the current revision, because until then it still refers to prims that may be gone.
    Observed<HydraScenes> hydra_scenes() const;
    Observed<HydraPage<hydra::ScenePrim>> hydra_prims(const HydraQuery& = {}) const; // The children of the prim.
    Observed<HydraPage<hydra::DataSource>> hydra_sources(const HydraQuery&) const;   // Of the prim, or in another one.
    Observed<HydraValue> hydra_value(const HydraQuery&) const;
    // They belong to the process, so they need no stage.
    Observed<Flags> debug_flags(const FlagQuery& = {}) const;

private:
    State state() const;
    // Why the stage cannot be read as of a revision, if it cannot.
    std::optional<Unavailable> unreadable(const std::optional<Revision>&) const;
    std::optional<Unavailable> unreadable(const Page&) const;
    // Cuts rows that were read as a whole down to the page.
    template<class Rows, class Row> Observed<Paged<Rows>> cut(Rows, std::vector<Row> Rows::*, const Page&) const;
    template<class Rows> Observed<Paged<Rows>> paged(Rows, std::size_t total, const Page&) const;
    std::optional<Unavailable> hydra_unreadable() const;
    // The scene index that the query asks about. Completes the query.
    Observed<const hydra::SceneIndices*> look(HydraQuery&) const;
    // Says where the next page starts.
    template<class Page> Observed<Page> finish(Page) const;

    const workbench::Workbench& workbench_;
    const DiagnosticLog& log_;
    const Host* host_;
    // Those that were asked about. Each hears that its scene changed, which is all that they cost a frame.
    struct Watched {
        hydra::SceneIndices scene;
        std::uint64_t number = 0;
    };
    mutable std::map<std::string, Watched> watched_; // By their keys.
    mutable std::uint64_t last_number_ = 0;          // Given to any of them.
};

} // namespace kumiusd::inspection
