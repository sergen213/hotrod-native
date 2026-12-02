add_library(hr_save STATIC
    profile_io.cpp
    profile_manager.cpp
    settings_cfg.cpp
    hiscores.cpp
    selftest_ops.cpp)
target_include_directories(hr_save PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_save PUBLIC hr_core hr_game PRIVATE hr_devtools)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_save)
