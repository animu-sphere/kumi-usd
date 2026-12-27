add_library(kumiusd_ui STATIC dispatch.cpp prim_panel.cpp property_panel.cpp)
target_link_libraries(kumiusd_ui PUBLIC kumiusd_workbench kumihimo::core PRIVATE kumiusd_options)
