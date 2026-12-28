# Connects to a session without a window, GPU or Kumihimo, also through the program that an MCP client starts.
add_executable(agent_test agent_test.cpp)
target_link_libraries(agent_test PRIVATE kumiusd_agent_mcp kumiusd_agent_pipe kumiusd_automation kumiusd_options)
add_dependencies(agent_test kumi-usd-mcp)
add_test(NAME agent COMMAND agent_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda"
    $<TARGET_FILE:kumi-usd-mcp>)
set(runtime_path)
foreach(directory IN LISTS KUMIUSD_RUNTIME_PATH)
    list(APPEND runtime_path "PATH=path_list_prepend:${directory}")
endforeach()
set_tests_properties(agent PROPERTIES ENVIRONMENT_MODIFICATION "${runtime_path}" LABELS headless TIMEOUT 60)
