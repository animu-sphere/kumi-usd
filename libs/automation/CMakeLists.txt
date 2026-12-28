add_library(kumiusd_automation STATIC agent.cpp command_text.cpp command_trace.cpp observation_text.cpp)
target_link_libraries(kumiusd_automation PUBLIC js kumiusd_inspection PRIVATE ar arch sdf usd kumiusd_options)
