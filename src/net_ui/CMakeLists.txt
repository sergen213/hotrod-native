# hr_net_ui: multiplayer menu screens 0x16..0x19 (setup + lobby) and their self-test ops, over hr_net.
add_library(hr_net_ui STATIC
    screens.cpp
    selftest_ops.cpp)
target_include_directories(hr_net_ui PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_net_ui PUBLIC hr_net hr_ui PRIVATE hr_race hr_game hr_core hr_devtools nlohmann_json::nlohmann_json)
