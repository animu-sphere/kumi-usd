# Needs no window, GPU or Kumihimo, which its link line also shows.
add_executable(automation_test automation_test.cpp)
target_link_libraries(automation_test PRIVATE kumiusd_automation hd sdf usdGeom kumiusd_options)
# Hydra's headers instantiate the shared_ptr atomics that C++20 deprecates.
target_compile_definitions(automation_test PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
kumiusd_add_headless_test(automation automation_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
