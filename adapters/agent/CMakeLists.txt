# Offers the operations of the agent through Kumihimo's server.
add_library(kumiusd_agent STATIC connection.cpp)
target_include_directories(kumiusd_agent PUBLIC "${PROJECT_SOURCE_DIR}/adapters")
target_link_libraries(kumiusd_agent PUBLIC kumiusd_automation kumihimo::agent_rpc PRIVATE kumiusd_options)

# What an MCP client starts. It needs no OpenUSD, so that it runs without its libraries in PATH.
add_executable(kumi-usd-mcp main.cpp)
target_link_libraries(kumi-usd-mcp PRIVATE kumihimo::agent_rpc kumiusd_options)
