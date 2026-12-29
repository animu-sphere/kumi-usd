# The environment in which the build starts its programs, for `cmake -E env --modify` and CTest's
# ENVIRONMENT_MODIFICATION. Nothing here changes the environment of CMake itself, or ends up in the package.

# OpenUSD finds its plugins beside its own libraries, so its DLLs are used in place through PATH, not copied.
set(KUMIUSD_RUNTIME_ENVIRONMENT "${PXR_CMAKE_DIR}/bin" "${PXR_CMAKE_DIR}/lib" ${Python3_RUNTIME_LIBRARY_DIRS})
list(TRANSFORM KUMIUSD_RUNTIME_ENVIRONMENT PREPEND "PATH=path_list_prepend:")

# Merlin and Lotus are optional: OpenUSD finds the plugins at run time if tools/setup-merlin.ps1 and
# tools/setup-lotus.ps1 have installed them. So are the USD 3DGS plugins, which tools/setup-3dgs.ps1 installs. Each format has a plugin of its own.
set(KUMIUSD_MERLIN_DIR "${PROJECT_SOURCE_DIR}/install/hydra-merlin")
set(KUMIUSD_LOTUS_DIR "${PROJECT_SOURCE_DIR}/install/hydra-lotus")
set(KUMIUSD_SPLATS_DIR "${PROJECT_SOURCE_DIR}/install/usd-3dgs-plugins")
set(KUMIUSD_SPLAT_FORMATS ply spz sog splat)
set(KUMIUSD_PLUGIN_ENVIRONMENT ${KUMIUSD_SPLAT_FORMATS})
list(TRANSFORM KUMIUSD_PLUGIN_ENVIRONMENT PREPEND "${KUMIUSD_SPLATS_DIR}/plugin/resources/gaussian-")
list(PREPEND KUMIUSD_PLUGIN_ENVIRONMENT "${KUMIUSD_MERLIN_DIR}/lib/usd/hdMerlin/resources"
    "${KUMIUSD_LOTUS_DIR}/lib/usd/hdLotus/resources")
list(TRANSFORM KUMIUSD_PLUGIN_ENVIRONMENT PREPEND "PXR_PLUGINPATH_NAME=path_list_append:")
