# Needs no window, GPU or Kumihimo, which its link line also shows.
add_executable(inspection_test inspection_test.cpp)
target_link_libraries(inspection_test PRIVATE kumiusd_inspection hd sdf usdGeom kumiusd_options)
# Hydra's headers instantiate the shared_ptr atomics that C++20 deprecates.
target_compile_definitions(inspection_test PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
kumiusd_add_headless_test(inspection inspection_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
