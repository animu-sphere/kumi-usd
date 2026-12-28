# Needs no window, GPU or Kumihimo, which its link line also shows.
add_executable(automation_test automation_test.cpp)
target_link_libraries(automation_test PRIVATE kumiusd_automation hd sdf usdGeom kumiusd_options)
# Hydra's headers instantiate the shared_ptr atomics that C++20 deprecates.
target_compile_definitions(automation_test PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
add_test(NAME automation COMMAND automation_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda")
set(runtime_path)
foreach(directory IN LISTS KUMIUSD_RUNTIME_PATH)
    list(APPEND runtime_path "PATH=path_list_prepend:${directory}")
endforeach()
set_tests_properties(automation PROPERTIES ENVIRONMENT_MODIFICATION "${runtime_path}" LABELS headless TIMEOUT 60)
