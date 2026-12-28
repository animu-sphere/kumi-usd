# Connects to a session without a window or GPU, also through the program that an MCP client starts.
add_executable(agent_test agent_test.cpp)
target_link_libraries(agent_test PRIVATE kumiusd_agent kumihimo::fonts_builtin
    kumihimo::default_fonts kumiusd_options)
add_dependencies(agent_test kumi-usd-mcp)
kumiusd_add_headless_test(agent agent_test "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda"
    $<TARGET_FILE:kumi-usd-mcp>)
