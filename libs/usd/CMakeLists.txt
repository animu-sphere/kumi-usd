add_library(kumiusd_usd STATIC opened_stage.cpp)
target_include_directories(kumiusd_usd PUBLIC "${PROJECT_SOURCE_DIR}/libs")
target_link_libraries(kumiusd_usd PUBLIC tf usd PRIVATE pcp sdf kumiusd_options)
