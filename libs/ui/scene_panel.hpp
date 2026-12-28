#pragma once

#include <hydra/scene_indices.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace kumiusd::ui {

// The Hydra scene debugger, as in usdview: what each scene index passes on, prim by prim, down to the values. It only
// looks, so what it shows is its own and no command's.
class ScenePanel {
public:
    // Registers the panel's states and commands, so construct it before the runtime mounts. The view is
    // apps/kumi-usd/views/scene.kumihimo.
    ScenePanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView);
    ScenePanel(const ScenePanel&) = delete;
    ScenePanel& operator=(const ScenePanel&) = delete;

    // Call while the runtime composes, and only while the panel is open. Fills the height it is given.
    kumihimo::authoring::Element compose() const;
    // Whether it is open, which the window's view reads. Nothing looks into Hydra while it is not.
    const kumihimo::Signal<bool>& open() const { return open_; }
    void toggle(kumihimo::authoring::Change&);
    // Shows what a person asked for since the last call and, if `follow`, also what changed in Hydra. False if the panel
    // already did. Call it between frames.
    bool show(bool follow);

private:
    // There are no more rows than this in each table.
    static constexpr std::size_t row_limit = 5000;
    using Tree = kumihimo::authoring::SharedRows<kumihimo::authoring::TreeTableRow>;
    using Items = kumihimo::authoring::SharedRows<kumihimo::authoring::TableRow>;
    using Records = std::vector<kumihimo::authoring::ViewRecord>;
    using Selected = std::vector<std::string>;
    // One row of a tree. The rows below it follow it.
    struct Row {
        std::string key;
        std::vector<std::string> cells;
        std::size_t depth = 1;
        bool branch = false, expanded = false;
        bool operator==(const Row&) const = default;
    };
    struct Value {
        std::string summary, note;
        bool indexed = false;
        std::vector<std::vector<std::string>> rows;
        bool operator==(const Value&) const = default;
    };
    // Everything that the panel shows.
    struct Content {
        std::vector<hydra::SceneIndexEntry> indices;
        std::string chosen;
        std::vector<Row> prims, sources;
        bool complete = true; // Neither tree left out rows.
        Selected prim, source;
        Value value;
        bool operator==(const Content&) const = default;
    };

    Content read();
    void add_prims(Content&, const hydra::ScenePrim&, std::size_t depth);
    void add_sources(Content&, const hydra::DataSourcePath&, std::size_t depth);
    Value read_value() const;
    static Tree tree_of(const std::vector<Row>&);

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    kumihimo::authoring::ViewScope placed_;
    hydra::SceneIndices scene_;
    // What a person chose. It stays when another scene index is chosen, so that the same prim can be compared.
    std::string index_;
    pxr::SdfPath prim_;
    std::string source_; // A key of `sources_`. Empty for none.
    std::set<pxr::SdfPath> expanded_prims_;
    std::set<std::string> expanded_sources_;               // By their keys, for every prim.
    std::map<std::string, hydra::DataSourcePath> sources_; // Those in the rows, by their keys.
    bool asked_ = false;                                   // Something was chosen since the last call of show().
    Content shown_;
    kumihimo::Signal<bool> open_, indexed_;
    kumihimo::Signal<Records> indices_;
    kumihimo::Signal<std::string> chosen_, summary_, note_, tree_note_;
    kumihimo::Signal<Tree> prim_items_, source_items_;
    kumihimo::Signal<Selected> selected_prim_, selected_source_;
    kumihimo::Signal<Items> value_items_;
};

} // namespace kumiusd::ui
