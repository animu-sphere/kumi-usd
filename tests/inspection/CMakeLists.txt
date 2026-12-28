# Needs no window, GPU or Kumihimo, which its link line also shows.
add_executable(inspection_test inspection_test.cpp)
target_link_libraries(inspection_test PRIVATE kumiusd_inspection sdf usdGeom kumiusd_options)
add_test(NAME inspection COMMAND inspection_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
set(runtime_path)
foreach(directory IN LISTS KUMIUSD_RUNTIME_PATH)
    list(APPEND runtime_path "PATH=path_list_prepend:${directory}")
endforeach()
set_tests_properties(inspection PROPERTIES ENVIRONMENT_MODIFICATION "${runtime_path}" LABELS headless TIMEOUT 60)
