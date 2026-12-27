add_library(kumiusd_ui STATIC camera_input.cpp dispatch.cpp prim_panel.cpp property_panel.cpp
    timeline_panel.cpp)
target_link_libraries(kumiusd_ui PUBLIC kumiusd_workbench kumihimo::core PRIVATE kumiusd_options)
