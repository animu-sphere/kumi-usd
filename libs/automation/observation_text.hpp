#pragma once

#include <inspection/observer.hpp>
#pragma warning(push, 0)
#include <pxr/base/js/value.h>
#pragma warning(pop)

namespace kumiusd::automation {

// Observations as JSON. Every text that can come from an asset is below a member named "asset", at any depth, and
// everything outside of those is the application's own. So whoever reads them can tell data from messages without
// knowing each field.
//
// Where there is another page, `next` in "asset" holds the arguments that ask for it, since they can name paths.
// Something unavailable is an object with only the member "unavailable", which has `why` and `reason`.
pxr::JsObject write_observation(const inspection::Session&);
pxr::JsObject write_observation(const inspection::Stage&);
pxr::JsObject write_observation(const inspection::Prims&);
pxr::JsObject write_observation(const inspection::Paged<workbench::PropertyRows>&);
pxr::JsObject write_observation(const inspection::Paged<workbench::ValueRows>&); // Without the curve of a spline.
pxr::JsObject write_observation(const inspection::Paged<workbench::MetadataRows>&);
pxr::JsObject write_observation(const inspection::Paged<workbench::LayerRows>&);
pxr::JsObject write_observation(const inspection::Paged<workbench::CompositionRows>&);
pxr::JsObject write_observation(const inspection::Presentation&);
pxr::JsObject write_observation(const inspection::Diagnostics&, std::size_t count); // As it was asked for.

pxr::JsObject write_observation(const inspection::HydraScenes&);
pxr::JsObject write_observation(const inspection::HydraPage<hydra::ScenePrim>&);
pxr::JsObject write_observation(const inspection::HydraPage<hydra::DataSource>&);
pxr::JsObject write_observation(const inspection::HydraValue&);
pxr::JsObject write_observation(const inspection::Flags&); // Their texts come from OpenUSD and its plugins.

pxr::JsObject write_unavailable(const inspection::Unavailable&); // `why` and `reason`.
pxr::JsArray write_diagnostics(const std::vector<usd::Diagnostic>&);

// The arguments of queries, in the same spelling. Reading throws std::runtime_error, as read_command() does.
inspection::PrimQuery read_prim_query(const pxr::JsObject&);
// Of an object and its page.
std::pair<pxr::SdfPath, inspection::Page> read_page(const pxr::JsObject&);
inspection::HydraQuery read_hydra_query(const pxr::JsObject&);
inspection::FlagQuery read_flag_query(const pxr::JsObject&);
// Of the messages: the number to start after, and how many.
std::pair<std::uint64_t, std::size_t> read_messages_query(const pxr::JsObject&);

} // namespace kumiusd::automation
