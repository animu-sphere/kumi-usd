# Runs the panels in Kumihimo's runtime, without a window or GPU.
add_executable(ui_test ui_test.cpp)
target_link_libraries(ui_test PRIVATE kumiusd_ui sdf tf hd kumihimo::fonts_builtin kumihimo::default_fonts kumiusd_options)
# Hydra's headers instantiate the shared_ptr atomics that C++20 deprecates.
target_compile_definitions(ui_test PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
add_test(NAME ui COMMAND ui_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda"
    "${PROJECT_SOURCE_DIR}/apps/kumi-usd/views")
set(runtime_path)
foreach(directory IN LISTS KUMIUSD_RUNTIME_PATH)
    list(APPEND runtime_path "PATH=path_list_prepend:${directory}")
endforeach()
set_tests_properties(ui PROPERTIES ENVIRONMENT_MODIFICATION "${runtime_path}" LABELS headless TIMEOUT 60)
