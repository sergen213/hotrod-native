# Game import from the original CD (.iso, .zip with the .iso, mounted CD): ISO9660/ZIP readers + vendored libunshield.
add_library(hr_install STATIC game_import.cpp)
target_include_directories(hr_install PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_install PUBLIC hr_core PRIVATE hr_unshield ZLIB::ZLIB)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_install)
