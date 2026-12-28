#include <hydra/scene_indices.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/imaging/hd/dataSource.h>
#include <pxr/imaging/hd/filteringSceneIndex.h>
#include <pxr/imaging/hd/sceneIndex.h>
#include <pxr/imaging/hd/sceneIndexObserver.h>
#pragma warning(pop)
#include <algorithm>
#include <functional>
#include <unordered_set>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::hydra {

namespace {

// Calls `visit` with each scene index, the first ones before their inputs, until it returns false.
void walk(const std::function<bool(const SceneIndexEntry&, const HdSceneIndexBaseRefPtr&)>& visit) {
    std::unordered_set<const HdSceneIndexBase*> seen; // Several can have the same input.
    const std::function<bool(const HdSceneIndexBaseRefPtr&, const SceneIndexEntry&)> enter =
        [&](const HdSceneIndexBaseRefPtr& index, const SceneIndexEntry& entry) {
            if (!index || !seen.insert(get_pointer(index)).second) return true;
            if (!visit(entry, index)) return false;
            const auto filtering = TfDynamic_cast<HdFilteringSceneIndexBaseRefPtr>(index);
            if (!filtering) return true;
            const auto inputs = filtering->GetInputScenes();
            for (std::size_t i = 0; i < inputs.size(); ++i)
                if (inputs[i] && !enter(inputs[i], {entry.key + "/" + std::to_string(i), inputs[i]->GetDisplayName(),
                                                    entry.depth + 1}))
                    return false;
            return true;
        };
    auto& registry = HdSceneIndexNameRegistry::GetInstance();
    auto names = registry.GetRegisteredNames(); // Of those that still exist, in no order.
    std::ranges::sort(names);
    for (const auto& name : names)
        if (!enter(registry.GetNamedSceneIndex(name), {name, name, 0})) return;
}

DataSource::Kind kind_of(const HdDataSourceBaseHandle& source) {
    if (HdContainerDataSource::Cast(source)) return DataSource::Kind::container;
    if (HdVectorDataSource::Cast(source)) return DataSource::Kind::vector;
    if (HdSampledDataSource::Cast(source)) return DataSource::Kind::value;
    if (HdBlockDataSource::Cast(source)) return DataSource::Kind::block;
    return DataSource::Kind::unknown;
}

TfToken element_name(std::size_t element) { return TfToken("i" + std::to_string(element)); }

HdDataSourceBaseHandle find(HdDataSourceBaseHandle source, const DataSourcePath& path) {
    for (const auto& name : path) {
        if (const auto container = HdContainerDataSource::Cast(source)) {
            source = container->Get(name);
        } else if (const auto vector = HdVectorDataSource::Cast(source)) {
            bool outside = false;
            const auto& text = name.GetString();
            const auto element = text.starts_with('i') ? TfStringToUInt64(text.substr(1), &outside) : 0;
            const bool named = !outside && element < vector->GetNumElements() && element_name(element) == name;
            source = named ? vector->GetElement(element) : nullptr;
        } else {
            return nullptr;
        }
    }
    return source;
}

} // namespace

struct SceneIndices::Impl : HdSceneIndexObserver {
    void PrimsAdded(const HdSceneIndexBase&, const AddedPrimEntries&) override { changed = true; }
    void PrimsRemoved(const HdSceneIndexBase&, const RemovedPrimEntries&) override { changed = true; }
    void PrimsDirtied(const HdSceneIndexBase&, const DirtiedPrimEntries&) override { changed = true; }
    void PrimsRenamed(const HdSceneIndexBase&, const RenamedPrimEntries&) override { changed = true; }

    void observe(const HdSceneIndexBaseRefPtr& other) {
        if (index) index->RemoveObserver(HdSceneIndexObserverPtr(this));
        index = other;
        if (index) index->AddObserver(HdSceneIndexObserverPtr(this));
    }

    HdSceneIndexBasePtr index; // Null as soon as the renderer lets go of it.
    bool changed = true;
};

SceneIndices::SceneIndices() : impl_(std::make_unique<Impl>()) {}
SceneIndices::~SceneIndices() { release(); }

std::vector<SceneIndexEntry> SceneIndices::list() {
    std::vector<SceneIndexEntry> result;
    walk([&](const SceneIndexEntry& entry, const HdSceneIndexBaseRefPtr&) {
        result.push_back(entry);
        return true;
    });
    return result;
}

void SceneIndices::choose(std::string key) {
    wanted_ = std::move(key);
    std::string found;
    HdSceneIndexBaseRefPtr index;
    walk([&](const SceneIndexEntry& entry, const HdSceneIndexBaseRefPtr& each) {
        if (!index || entry.key == wanted_) {
            index = each;
            found = entry.key;
        }
        return entry.key != wanted_;
    });
    if (found == found_ && get_pointer(index) == get_pointer(impl_->index)) return;
    found_ = std::move(found);
    impl_->observe(index);
    impl_->changed = true;
}

void SceneIndices::release() {
    impl_->observe(nullptr);
    found_.clear();
    impl_->changed = true;
}

bool SceneIndices::take_changes() {
    // One that left the chain can live on, and others can join it, neither of which an observer hears of.
    choose(wanted_);
    if (auto entries = list(); entries != listed_) {
        listed_ = std::move(entries);
        impl_->changed = true;
    }
    return std::exchange(impl_->changed, false);
}

bool SceneIndices::has(const SdfPath& path) const {
    return impl_->index && !path.IsEmpty() && (path.IsAbsoluteRootPath() || impl_->index->GetPrim(path));
}

bool SceneIndices::has(const SdfPath& prim, const DataSourcePath& path) const {
    return has(prim) && find(impl_->index->GetPrim(prim).dataSource, path);
}

Listed<ScenePrim> SceneIndices::children(const SdfPath& path, std::size_t first, std::size_t count) const {
    Listed<ScenePrim> result;
    if (!impl_->index) return result;
    const auto paths = impl_->index->GetChildPrimPaths(path);
    result.total = paths.size();
    for (std::size_t i = std::min(first, paths.size()); i < paths.size() && result.rows.size() < count; ++i)
        result.rows.push_back({paths[i], impl_->index->GetPrim(paths[i]).primType.GetString()});
    return result;
}

Listed<DataSource> SceneIndices::data_sources(const SdfPath& prim, const DataSourcePath& path, std::size_t first,
                                              std::size_t count) const {
    Listed<DataSource> result;
    if (!impl_->index) return result;
    const auto source = find(impl_->index->GetPrim(prim).dataSource, path);
    const auto wanted = [&](std::size_t at) { return at >= first && at - first < count; };
    if (const auto container = HdContainerDataSource::Cast(source)) {
        TfToken::Set seen; // A container may repeat a name.
        for (const auto& name : container->GetNames()) {
            if (!seen.insert(name).second || !wanted(result.total++)) continue;
            if (const auto child = container->Get(name)) result.rows.push_back({name, kind_of(child)});
        }
    } else if (const auto vector = HdVectorDataSource::Cast(source)) {
        result.total = vector->GetNumElements();
        for (std::size_t i = first; i < result.total && wanted(i); ++i)
            result.rows.push_back({element_name(i), kind_of(vector->GetElement(i))});
    }
    return result;
}

std::optional<VtValue> SceneIndices::value(const SdfPath& prim, const DataSourcePath& path) const {
    if (!impl_->index) return std::nullopt;
    const auto source = HdSampledDataSource::Cast(find(impl_->index->GetPrim(prim).dataSource, path));
    return source ? std::optional(source->GetValue(0)) : std::nullopt;
}

} // namespace kumiusd::hydra
