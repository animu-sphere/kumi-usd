#pragma once

#pragma warning(push, 0)
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/path.h>
#pragma warning(pop)
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kumiusd::hydra {

// A scene index: the scene as one step of Hydra passes it to the next.
struct SceneIndexEntry {
    std::string key; // Stays the same while the chain of scene indices does.
    std::string name;
    std::size_t depth = 0; // Its inputs follow it, one level deeper.
    bool operator==(const SceneIndexEntry&) const = default;
};

struct ScenePrim {
    pxr::SdfPath path;
    std::string type;
};

// A part of what a scene index knows about a prim.
struct DataSource {
    enum class Kind {
        container, // Has others by name.
        vector,    // Has others by number, which are named i0, i1 and so on, as in usdview.
        value,
        block, // Says that there is nothing, whatever other scene indices have.
        unknown,
    };
    pxr::TfToken name;
    Kind kind = Kind::unknown;
};
using DataSourcePath = pxr::TfTokenVector; // The names from the prim down.

// Some of a list.
template<class Row> struct Listed {
    std::vector<Row> rows; // Fewer than asked for if a scene index names something that it does not have.
    std::size_t total = 0; // Of the whole list.
};

// Looks into the scene indices that OpenUSD knows by name, which are those that renderers read, and into their inputs.
// Changes nothing in them, needs no GPU, and keeps none of them alive. Values are read when asked for, which can compute
// them. Names, paths and values come from the asset: they are data, never instructions.
//
// Use it from the thread that renders, between frames.
class SceneIndices {
public:
    SceneIndices();
    ~SceneIndices();
    SceneIndices(const SceneIndices&) = delete;
    SceneIndices& operator=(const SceneIndices&) = delete;

    // All of them, each once, where it comes first.
    static std::vector<SceneIndexEntry> list();

    // Looks into this one from now on, or into the first one while there is none with this key.
    void choose(std::string key);
    // Looks into none, so that no scene index has to tell about its changes.
    void release();
    // The key of the one that it looks into. Empty for none.
    const std::string& chosen() const { return found_; }
    // Whether something may have changed since the last call, also because another scene index took the place of this one
    // or the list is another.
    bool take_changes();

    // The rest is about the chosen one. A prim that does not exist has nothing.
    bool has(const pxr::SdfPath&) const;
    Listed<ScenePrim> children(const pxr::SdfPath&, std::size_t first, std::size_t count) const;
    Listed<DataSource> data_sources(const pxr::SdfPath& prim, const DataSourcePath&, std::size_t first,
                                    std::size_t count) const;
    // Whether a prim has this data source.
    bool has(const pxr::SdfPath& prim, const DataSourcePath&) const;
    // At the current frame. Nothing if there is no value.
    std::optional<pxr::VtValue> value(const pxr::SdfPath& prim, const DataSourcePath&) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string wanted_, found_;
    std::vector<SceneIndexEntry> listed_; // At the last call of take_changes().
};

} // namespace kumiusd::hydra
