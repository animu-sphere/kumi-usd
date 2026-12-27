add_library(kumiusd_workbench STATIC prim_rows.cpp property_rows.cpp workbench.cpp)
target_link_libraries(kumiusd_workbench PUBLIC kumiusd_usd PRIVATE kumiusd_options)
