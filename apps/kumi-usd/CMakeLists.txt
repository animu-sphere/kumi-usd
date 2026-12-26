add_executable(kumi-usd main.cpp test_pattern.cpp)
target_link_libraries(kumi-usd PRIVATE kumiusd_host_win32 kumiusd_hgi_vulkan kumihimo::fonts_builtin
    kumihimo::default_fonts kumiusd_options)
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
set(run_arguments ${runtime_path})
list(TRANSFORM run_arguments PREPEND "--modify;")
add_custom_target(run COMMAND ${CMAKE_COMMAND} -E env ${run_arguments} $<TARGET_FILE:kumi-usd>
    USES_TERMINAL COMMAND_EXPAND_LISTS VERBATIM)

if(BUILD_TESTING)
    # Needs a desktop session, a Vulkan 1.3 device and the Khronos validation layer.
    add_test(NAME native.external_texture_window COMMAND kumi-usd --smoke)
    set_tests_properties(native.external_texture_window PROPERTIES
        ENVIRONMENT "HGIVULKAN_DEBUG=1"
        ENVIRONMENT_MODIFICATION "${runtime_path}"
        FAIL_REGULAR_EXPRESSION "VULKAN_ERROR;Coding Error" # Also catches errors raised while shutting down.
        LABELS native
        TIMEOUT 120)
endif()
