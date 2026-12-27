# Needs no window, GPU or Kumihimo, which its link line also shows.
add_executable(workbench_test workbench_test.cpp)
target_link_libraries(workbench_test PRIVATE kumiusd_workbench sdf usdGeom kumiusd_options)
add_test(NAME workbench COMMAND workbench_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
set(runtime_path)
foreach(directory IN LISTS KUMIUSD_RUNTIME_PATH)
    list(APPEND runtime_path "PATH=path_list_prepend:${directory}")
endforeach()
set_tests_properties(workbench PROPERTIES ENVIRONMENT_MODIFICATION "${runtime_path}" LABELS headless TIMEOUT 60)
