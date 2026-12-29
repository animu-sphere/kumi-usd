# The program's own checks, which operate its window. Their code is here, and compiled into the program. These need a desktop session, a Vulkan 1.3 device and the Khronos
# validation layer.
set(fixtures "${PROJECT_SOURCE_DIR}/tests/fixtures")
set(directory WORKING_DIRECTORY "$<TARGET_FILE_DIR:kumi-usd>")
add_test(NAME native.storm_scene_window COMMAND kumi-usd --smoke "${fixtures}/flat_shapes.usda" ${directory})
add_test(NAME native.merlin_scene_window
    COMMAND kumi-usd --smoke --renderer HdMerlinRendererPlugin "${fixtures}/flat_shapes.usda" ${directory})
add_test(NAME native.lotus_scene_window
    COMMAND kumi-usd --smoke --renderer HdLotusRendererPlugin "${fixtures}/flat_shapes.usda" ${directory})
# With a renderer of the tests, which can be paused and stopped.
add_test(NAME native.renderer_controls
    COMMAND kumi-usd --smoke --renderer KumiTestRendererPlugin "${fixtures}/flat_shapes.usda" ${directory})
add_test(NAME native.gaussian_splats COMMAND kumi-usd --smoke --splats "${KUMIUSD_SPLATS_DIR}/tests/fixtures"
    --renderer HdMerlinRendererPlugin "${fixtures}/splats.usda" ${directory})

# So that building only the program is enough to run these.
add_dependencies(kumi-usd kumiusd_test_renderer)
set(environment ${KUMIUSD_RUNTIME_ENVIRONMENT} ${KUMIUSD_PLUGIN_ENVIRONMENT}
    "PXR_PLUGINPATH_NAME=path_list_append:$<TARGET_PROPERTY:kumiusd_test_renderer,BINARY_DIR>/plugin")
set_tests_properties(native.storm_scene_window native.merlin_scene_window native.lotus_scene_window
    native.renderer_controls native.gaussian_splats PROPERTIES
    ENVIRONMENT HGIVULKAN_DEBUG=1
    ENVIRONMENT_MODIFICATION "${environment}"
    FAIL_REGULAR_EXPRESSION "OpenUSD error;VULKAN_ERROR;Coding Error" # Also catches errors raised while shutting down.
    LABELS native
    TIMEOUT 120)

# CTest lists them as disabled when what they need was absent at configure time.
if(NOT EXISTS "${KUMIUSD_MERLIN_DIR}/lib/usd/hdMerlin/resources/plugInfo.json")
    set_tests_properties(native.merlin_scene_window native.gaussian_splats PROPERTIES DISABLED TRUE)
endif()
if(NOT EXISTS "${KUMIUSD_LOTUS_DIR}/lib/usd/hdLotus/resources/plugInfo.json")
    set_tests_properties(native.lotus_scene_window PROPERTIES DISABLED TRUE)
endif()
if(NOT EXISTS "${KUMIUSD_SPLATS_DIR}/plugin/resources/gaussian-ply/plugInfo.json")
    set_tests_properties(native.gaussian_splats PROPERTIES DISABLED TRUE)
endif()
