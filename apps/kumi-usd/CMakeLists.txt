add_executable(kumi-usd main.cpp frame_report.cpp viewport.cpp utf8.manifest)
target_link_libraries(kumi-usd PRIVATE kumiusd_host_win32 kumiusd_hgi_vulkan kumiusd_hydra
    kumiusd_agent kumiusd_automation kumiusd_inspection kumiusd_ui hd hio kumihimo::fonts_builtin kumihimo::default_fonts kumiusd_options)
set_source_files_properties(main.cpp PROPERTIES COMPILE_DEFINITIONS KUMIUSD_VERSION="${PROJECT_VERSION}")
add_dependencies(kumi-usd kumihimo_vulkan_shaders)
# Checks the views and writes them beside the program, which reads them when it starts.
kumihimo_add_documents(kumi-usd ROOT views OUTPUT_DIRECTORY views
    FILES views/agent.kumihimo views/camera_panel.kumihimo views/debug_flags.kumihimo views/inspector.kumihimo views/prims.kumihimo views/properties.kumihimo
        views/renderer_dialog.kumihimo views/scene.kumihimo views/timeline.kumihimo views/view_menu.kumihimo views/viewport.kumihimo views/window.kumihimo)
add_custom_command(TARGET kumi-usd POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:kumi-usd>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KUMIHIMO_VULKAN_PRIMITIVE_SHADERS}
        "$<TARGET_FILE_DIR:kumi-usd>/shaders"
    VERBATIM)

# The program finds its views and shaders beside itself. OpenUSD, the renderers and the plugins are not installed.
install(TARGETS kumi-usd kumi-usd-mcp RUNTIME DESTINATION bin COMPONENT program)
install(DIRECTORY "$<TARGET_FILE_DIR:kumi-usd>/views" "$<TARGET_FILE_DIR:kumi-usd>/shaders" DESTINATION bin
    COMPONENT program)
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md" DESTINATION share/kumi-usd
    COMPONENT program)

set(runtime_path)
foreach(directory IN LISTS KUMIUSD_RUNTIME_PATH)
    list(APPEND runtime_path "PATH=path_list_prepend:${directory}")
endforeach()
set(fixture "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
set(KUMIUSD_RUN_STAGE "${fixture}" CACHE FILEPATH "The stage that the run target opens")
# Merlin is optional: OpenUSD finds the plugin at run time if tools/setup-merlin.ps1 has installed it.
set(merlin_plugin "${PROJECT_SOURCE_DIR}/install/hydra-merlin/lib/usd/hdMerlin/resources")
list(APPEND runtime_path "PXR_PLUGINPATH_NAME=path_list_append:${merlin_plugin}")
# So are the USD 3DGS plugins, which tools/setup-3dgs.ps1 installs. Each format has a plugin of its own.
set(splat_plugins "${PROJECT_SOURCE_DIR}/install/usd-3dgs-plugins")
foreach(format IN ITEMS ply spz sog splat)
    list(APPEND runtime_path
        "PXR_PLUGINPATH_NAME=path_list_append:${splat_plugins}/plugin/resources/gaussian-${format}")
endforeach()
set(KUMIUSD_RUN_RENDERER HdStormRendererPlugin CACHE STRING "The Hydra renderer that the run target uses")
set(run_arguments ${runtime_path})
list(TRANSFORM run_arguments PREPEND "--modify;")
add_custom_target(run COMMAND ${CMAKE_COMMAND} -E env ${run_arguments}
        $<TARGET_FILE:kumi-usd> --renderer ${KUMIUSD_RUN_RENDERER} "${KUMIUSD_RUN_STAGE}"
    USES_TERMINAL COMMAND_EXPAND_LISTS VERBATIM)

if(BUILD_TESTING)
    # These need a desktop session, a Vulkan 1.3 device and the Khronos validation layer.
    add_test(NAME native.storm_scene_window COMMAND kumi-usd --smoke "${fixture}")
    add_test(NAME native.merlin_scene_window COMMAND kumi-usd --smoke --renderer HdMerlinRendererPlugin "${fixture}")
    # With a renderer of the tests, which can be paused and stopped.
    add_test(NAME native.renderer_controls COMMAND kumi-usd --smoke --renderer KumiTestRendererPlugin "${fixture}")
    add_test(NAME native.gaussian_splats COMMAND kumi-usd --smoke --splats "${splat_plugins}/tests/fixtures"
        --renderer HdMerlinRendererPlugin "${PROJECT_SOURCE_DIR}/tests/fixtures/splats.usda")
    add_dependencies(kumi-usd kumiusd_test_renderer)
    list(APPEND runtime_path "PXR_PLUGINPATH_NAME=path_list_append:$<TARGET_PROPERTY:kumiusd_test_renderer,BINARY_DIR>/plugin")
    set_tests_properties(native.storm_scene_window native.merlin_scene_window native.renderer_controls
        native.gaussian_splats PROPERTIES
        ENVIRONMENT HGIVULKAN_DEBUG=1
        ENVIRONMENT_MODIFICATION "${runtime_path}"
        FAIL_REGULAR_EXPRESSION "OpenUSD error;VULKAN_ERROR;Coding Error" # Also catches errors raised while shutting down.
        LABELS native
        TIMEOUT 120)
    # CTest lists them as disabled when what they need was absent at configure time.
    if(NOT EXISTS "${merlin_plugin}/plugInfo.json")
        set_tests_properties(native.merlin_scene_window native.gaussian_splats PROPERTIES DISABLED TRUE)
    endif()
    if(NOT EXISTS "${splat_plugins}/plugin/resources/gaussian-ply/plugInfo.json")
        set_tests_properties(native.gaussian_splats PROPERTIES DISABLED TRUE)
    endif()
endif()
