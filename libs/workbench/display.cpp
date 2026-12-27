#include <workbench/display.hpp>
#pragma warning(push, 0)
#include <pxr/usd/usdGeom/tokens.h>
#pragma warning(pop)

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

float refinement(Complexity complexity) { return 1 + 0.1f * float(complexity); }

TfTokenVector tokens(const Purposes& purposes) {
    TfTokenVector result{UsdGeomTokens->default_};
    if (purposes.guide) result.push_back(UsdGeomTokens->guide);
    if (purposes.proxy) result.push_back(UsdGeomTokens->proxy);
    if (purposes.render) result.push_back(UsdGeomTokens->render);
    return result;
}

GfVec4f color(Background background) {
    switch (background) {
        case Background::black:
            return {0, 0, 0, 1};
        case Background::dark_grey:
            break;
        case Background::light_grey:
            return {0.45626f, 0.45626f, 0.45626f, 1};
        case Background::white:
            return {1, 1, 1, 1};
    }
    return {0.07074f, 0.07074f, 0.07074f, 1};
}

} // namespace kumiusd::workbench
