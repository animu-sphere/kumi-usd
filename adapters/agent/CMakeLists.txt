# The pipe between an application and the program that an MCP client starts. That program needs only OpenUSD's `js`.
add_library(kumiusd_agent_pipe STATIC pipe.cpp)
target_include_directories(kumiusd_agent_pipe PUBLIC "${PROJECT_SOURCE_DIR}/adapters")
target_link_libraries(kumiusd_agent_pipe PRIVATE advapi32 kumiusd_options)

add_library(kumiusd_agent_mcp STATIC mcp.cpp)
target_include_directories(kumiusd_agent_mcp PUBLIC "${PROJECT_SOURCE_DIR}/adapters" "${PROJECT_SOURCE_DIR}/libs")
target_link_libraries(kumiusd_agent_mcp PUBLIC js PRIVATE kumiusd_options)

add_executable(kumi-usd-mcp main.cpp)
target_link_libraries(kumi-usd-mcp PRIVATE kumiusd_agent_mcp kumiusd_agent_pipe kumiusd_options)
