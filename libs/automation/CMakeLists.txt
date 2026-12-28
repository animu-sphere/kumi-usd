add_library(kumiusd_automation STATIC command_text.cpp command_trace.cpp)
target_link_libraries(kumiusd_automation PUBLIC js kumiusd_workbench PRIVATE ar arch sdf usd kumiusd_options)
