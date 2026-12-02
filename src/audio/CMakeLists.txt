add_library(hr_audio STATIC
    sample.cpp
    mixer.cpp
    device.cpp
    sound_system.cpp
    game_sounds.cpp
    engine_sound.cpp
    selftest_ops.cpp)
target_include_directories(hr_audio PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_audio PUBLIC hr_core glm::glm SDL3::SDL3 PRIVATE hr_stb hr_devtools)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_audio)
