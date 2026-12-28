# Runs the panels in Kumihimo's runtime, without a window or GPU.
add_executable(ui_test ui_test.cpp)
target_link_libraries(ui_test PRIVATE kumiusd_ui sdf tf hd kumihimo::fonts_builtin kumihimo::default_fonts kumiusd_options)
# Hydra's headers instantiate the shared_ptr atomics that C++20 deprecates.
target_compile_definitions(ui_test PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
kumiusd_add_headless_test(ui ui_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda"
    "${PROJECT_SOURCE_DIR}/apps/kumi-usd/views")
