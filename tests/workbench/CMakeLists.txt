# Needs no window, GPU or Kumihimo, which its link line also shows.
add_executable(workbench_test workbench_test.cpp)
target_link_libraries(workbench_test PRIVATE kumiusd_workbench sdf usdGeom kumiusd_options)
kumiusd_add_headless_test(workbench workbench_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
