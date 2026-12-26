add_executable(kumi-usd main.cpp viewport.cpp)
target_link_libraries(kumi-usd PRIVATE kumiusd_host_win32 kumiusd_hgi_vulkan kumiusd_hydra
    kumihimo::fonts_builtin kumihimo::default_fonts kumiusd_options)
add_dependencies(kumi-usd kumihimo_vulkan_shaders)
add_custom_command(TARGET kumi-usd POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:kumi-usd>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KUMIHIMO_VULKAN_PRIMITIVE_SHADERS}
        "$<TARGET_FILE_DIR:kumi-usd>/shaders"
    VERBATIM)

set(runtime_path)
foreach(directory IN LISTS KUMIUSD_RUNTIME_PATH)
    list(APPEND runtime_path "PATH=path_list_prepend:${directory}")
endforeach()
set(fixture "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
set(KUMIUSD_RUN_STAGE "${fixture}" CACHE FILEPATH "The stage that the run target opens")
set(run_arguments ${runtime_path})
list(TRANSFORM run_arguments PREPEND "--modify;")
add_custom_target(run COMMAND ${CMAKE_COMMAND} -E env ${run_arguments} HGI_ENABLE_VULKAN=1
        $<TARGET_FILE:kumi-usd> "${KUMIUSD_RUN_STAGE}"
    USES_TERMINAL COMMAND_EXPAND_LISTS VERBATIM)

if(BUILD_TESTING)
    # Needs a desktop session, a Vulkan 1.3 device and the Khronos validation layer.
    add_test(NAME native.storm_scene_window COMMAND kumi-usd --smoke "${fixture}")
    set_tests_properties(native.storm_scene_window PROPERTIES
        ENVIRONMENT "HGIVULKAN_DEBUG=1;HGI_ENABLE_VULKAN=1"
        ENVIRONMENT_MODIFICATION "${runtime_path}"
        FAIL_REGULAR_EXPRESSION "OpenUSD error;VULKAN_ERROR;Coding Error" # Also catches errors raised while shutting down.
        LABELS native
        TIMEOUT 120)
endif()
