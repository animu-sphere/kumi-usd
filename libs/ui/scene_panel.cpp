#include <ui/dispatch.hpp>
#include <ui/scene_panel.hpp>
#include <workbench/value_text.hpp>
#include <algorithm>
#include <array>
#include <functional>
#include <numeric>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using hydra::DataSource;

namespace {

constexpr auto prims_id = "scene-prims", sources_id = "scene-sources", value_id = "scene-value"; // In the view.

// A key for the names from a prim to a data source. Names can hold any bytes, also the separator, so all but plain
// characters are spelled out.
std::string key_of(const hydra::DataSourcePath& path) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string result;
    for (const auto& name : path) {
        if (!result.empty()) result += '/';
        for (const unsigned char byte : name.GetString())
            if (byte > ' ' && byte < 0x7f && byte != '/' && byte != '~')
                result += char(byte);
            else
                result += {'~', digits[byte >> 4], digits[byte & 15]};
        if (name.IsEmpty()) result += '~';
    }
    return result;
}

const char* describe(DataSource::Kind kind) {
    switch (kind) {
        case DataSource::Kind::container:
            return "Container";
        case DataSource::Kind::vector:
            return "Vector";
        case DataSource::Kind::value:
            return "Value";
        case DataSource::Kind::block:
            return "Block";
        default:
            return "Unknown";
    }
}

// The key of the row of a table that requested a command, by its ID or that of its disclosure triangle.
std::string requested_row(const authoring::Change& change, std::string_view table) {
    const std::string_view control = change.control();
    for (const std::string_view part : {"-item-", "-toggle-"}) {
        const auto prefix = std::string(table) + std::string(part);
        if (control.starts_with(prefix)) return std::string(control.substr(prefix.size()));
    }
    return {};
}

template<class Set, class Key> void flip(Set& set, const Key& key) {
    if (!set.erase(key)) set.insert(key);
}

} // namespace

ScenePanel::ScenePanel(authoring::Runtime& runtime, authoring::LoadedView view)
    : runtime_(runtime), view_(std::move(view)), expanded_prims_{pxr::SdfPath::AbsoluteRootPath()},
      open_(runtime.state("scene-open", false)), indexed_(runtime.state("scene-indexed", false)),
      indices_(runtime.state("scene-indices", Records{})), chosen_(runtime.state("scene-chosen", std::string())),
      summary_(runtime.state("scene-summary", std::string())), note_(runtime.state("scene-note", std::string())),
      tree_note_(runtime.state("scene-tree-note", std::string())),
      prim_items_(runtime.state("scene-prims", tree_of({}))),
      source_items_(runtime.state("scene-sources", tree_of({}))),
      selected_prim_(runtime.state("scene-selected-prim", Selected{})),
      selected_source_(runtime.state("scene-selected-source", Selected{})),
      value_items_(runtime.state("scene-value", authoring::share_rows(std::vector<authoring::TableRow>{}))) {
    // Each only notes what was asked for, and show() reads it afterwards.
    const auto command = [&](const char* id, const char* label, std::function<void(const authoring::Change&)> run) {
        view_.command(id, take(runtime.command(authoring::Command(id, label).run(
                              [this, run = std::move(run)](authoring::Change& change) {
                                  run(change);
                                  asked_ = true;
                              }))));
    };
    command("scene.index", "Choose scene index", [this](const authoring::Change& change) {
        if (change.chosen()) index_ = *change.chosen();
    });
    command("scene.prim", "Select prim",
            [this](const authoring::Change& change) { prim_ = pxr::SdfPath(requested_row(change, prims_id)); });
    command("scene.expand_prim", "Expand or collapse prim", [this](const authoring::Change& change) {
        flip(expanded_prims_, pxr::SdfPath(requested_row(change, prims_id)));
    });
    command("scene.source", "Select data source",
            [this](const authoring::Change& change) { source_ = requested_row(change, sources_id); });
    command("scene.expand_source", "Expand or collapse data source",
            [this](const authoring::Change& change) { flip(expanded_sources_, requested_row(change, sources_id)); });
    command("scene.scroll", "Scroll", [](const authoring::Change&) {}); // The runtime scrolls by itself.
    view_.command(
        "scene.close",
        take(runtime.command(
            authoring::Command("scene.close", "Close").run([this](authoring::Change& change) { toggle(change); }))));
    view_.list("indices", authoring::Value<Records>(indices_))
        .list("selected_prim", authoring::Value<Selected>(selected_prim_))
        .list("selected_source", authoring::Value<Selected>(selected_source_));
    view_.value("chosen", chosen_).value("summary", summary_).value("note", note_).value("tree_note", tree_note_);
    view_.bind("indexed", indexed_);
    for (const std::string table : {"prims", "sources", "value"})
        view_.bind(table + "_widths", runtime.state("scene_" + table + "_widths", authoring::ColumnWidths{}));
    view_.data("prims", authoring::Value<Tree>(prim_items_))
        .data("sources", authoring::Value<Tree>(source_items_))
        .data("value", authoring::Value<Items>(value_items_));
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element ScenePanel::compose() const { return take(view_.compose(placed_)); }

void ScenePanel::toggle(authoring::Change& change) {
    change.set(open_, !open_.read());
    asked_ = true;
}

ScenePanel::Tree ScenePanel::tree_of(const std::vector<Row>& rows) {
    std::size_t at = 0;
    const std::function<authoring::TreeTableRow()> next = [&] {
        const auto& row = rows[at++];
        authoring::TreeTableRow item{.key = row.key};
        for (const auto& cell : row.cells) item.cells.push_back({cell});
        if (row.branch) {
            item.expanded = row.expanded;
            item.unloaded_children = !row.expanded;
        }
        while (at < rows.size() && rows[at].depth > row.depth) item.children.push_back(next());
        return item;
    };
    std::vector<authoring::TreeTableRow> items;
    while (at < rows.size()) items.push_back(next());
    return authoring::share_rows(std::move(items));
}

// Like usdview, takes every prim for a branch until it was expanded, because looking for the children of all would read
// one more level of the scene.
void ScenePanel::add_prims(Content& content, const hydra::ScenePrim& prim, std::size_t depth) {
    const auto at = content.prims.size();
    const auto name = prim.path.IsAbsoluteRootPath() ? "root" : prim.path.GetName();
    content.prims.push_back(
        {prim.path.GetString(), {workbench::one_line(name), workbench::one_line(prim.type)}, depth});
    if (prim.path == prim_) content.prim = {prim.path.GetString()};
    if (depth == kumihimo::max_tree_depth) return;
    content.prims[at].branch = true;
    if (!expanded_prims_.contains(prim.path)) return;
    const auto room = row_limit - content.prims.size();
    const auto children = scene_.children(prim.path, 0, room);
    if (children.total > room) content.complete = false;
    for (const auto& child : children.rows) {
        if (content.prims.size() == row_limit) {
            content.complete = false;
            break;
        }
        add_prims(content, child, depth + 1);
    }
    content.prims[at].expanded = content.prims.size() > at + 1;
    content.prims[at].branch = children.total > 0;
}

void ScenePanel::add_sources(Content& content, const hydra::DataSourcePath& path, std::size_t depth) {
    const auto room = row_limit - content.sources.size();
    const auto sources = scene_.data_sources(prim_, path, 0, room);
    if (sources.total > room) content.complete = false;
    for (const auto& [name, kind] : sources.rows) {
        if (content.sources.size() == row_limit) {
            content.complete = false;
            return;
        }
        auto inner = path;
        inner.push_back(name);
        const auto key = key_of(inner);
        const auto at = content.sources.size();
        content.sources.push_back({key, {workbench::one_line(name.GetString()), describe(kind)}, depth});
        if (key == source_) content.source = {key};
        sources_.emplace(key, inner);
        if ((kind != DataSource::Kind::container && kind != DataSource::Kind::vector) ||
            depth == kumihimo::max_tree_depth)
            continue;
        content.sources[at].branch = true;
        if (!expanded_sources_.contains(key)) continue;
        add_sources(content, inner, depth + 1);
        content.sources[at].expanded = content.sources[at].branch = content.sources.size() > at + 1;
    }
}

ScenePanel::Value ScenePanel::read_value() const {
    const auto source = sources_.find(source_);
    if (source == sources_.end()) return {.summary = "No data source selected"};
    const auto name = workbench::one_line(source->second.back().GetString());
    const auto value = scene_.value(prim_, source->second);
    if (!value) return {.summary = name + ": no value of its own"};
    if (value->IsEmpty()) return {.summary = name + ": empty"};
    Value result{.summary = name + ": " + workbench::one_line(value->GetTypeName())};
    if (value->IsArrayValued()) {
        const auto size = value->GetArraySize();
        std::vector<std::size_t> elements(std::min(size, row_limit));
        std::iota(elements.begin(), elements.end(), std::size_t(0));
        result.indexed = true;
        result.summary += ", " + std::to_string(size) + (size == 1 ? " element" : " elements");
        if (size > row_limit) result.note = "The first " + std::to_string(row_limit) + " elements";
        for (auto& line : workbench::describe_each(*value, elements))
            result.rows.push_back({std::to_string(result.rows.size()), std::move(line)});
    } else {
        bool complete = true;
        for (auto& line : workbench::lines_of(*value, row_limit, complete)) result.rows.push_back({std::move(line)});
        if (!complete) result.note = "The first " + std::to_string(row_limit) + " lines";
    }
    return result;
}

ScenePanel::Content ScenePanel::read() {
    Content content{.indices = hydra::SceneIndices::list()};
    scene_.choose(index_);
    content.chosen = scene_.chosen();
    sources_.clear();
    if (!content.chosen.empty()) {
        add_prims(content, {pxr::SdfPath::AbsoluteRootPath(), {}}, 1);
        if (scene_.has(prim_)) add_sources(content, {}, 1);
    }
    content.value = read_value();
    return content;
}

bool ScenePanel::show(bool follow) {
    const bool asked = std::exchange(asked_, false);
    if (!open_.read()) {
        if (asked) scene_.release();
        return asked;
    }
    const bool changed = follow && scene_.take_changes();
    if (!asked && !changed) return false;
    auto content = read();
    scene_.take_changes(); // Those that were just read.
    if (content == shown_) return false;
    const bool other_index = content.chosen != shown_.chosen, other_prim = content.prim != shown_.prim;
    const bool other_value = other_index || other_prim || content.source != shown_.source;
    take(runtime_.update([&](authoring::Change& change) {
        const auto to_top = [&](const char* id) {
            if (runtime_.scroll(id)) change.scroll(id, {0, 0});
        };
        if (content.indices != shown_.indices) {
            Records records;
            for (const auto& [key, name, depth] : content.indices)
                records.push_back({{"key", key}, {"label", std::string(depth * 2, ' ') + workbench::one_line(name)}});
            change.set(indices_, std::move(records));
        }
        change.set(chosen_, content.chosen);
        // Shared rows equal only their own copies, so the same ones again would be taken in as new.
        if (content.prims != shown_.prims) change.set(prim_items_, tree_of(content.prims));
        if (content.sources != shown_.sources) change.set(source_items_, tree_of(content.sources));
        change.set(selected_prim_, content.prim);
        change.set(selected_source_, content.source);
        change.set(tree_note_, content.complete
                                   ? std::string()
                                   : "A list ends after " + std::to_string(row_limit) + " rows. Collapse some.");
        const auto& value = content.value;
        if (value.rows != shown_.value.rows) {
            std::vector<authoring::TableRow> rows;
            for (const auto& cells : value.rows) rows.push_back({.key = std::to_string(rows.size()), .cells = cells});
            change.set(value_items_, authoring::share_rows(std::move(rows)));
        }
        change.set(indexed_, value.indexed);
        change.set(summary_, value.summary);
        change.set(note_, value.note);
        if (other_prim) to_top(sources_id);
        if (other_value) to_top(value_id);
    }));
    shown_ = std::move(content);
    return true;
}

} // namespace kumiusd::ui
