# hr_career_ui: career screens (hub: calendar, map, racers, stats, shopper, career/awards, magazine; garage screens).
file(GLOB HR_CAREER_UI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(hr_career_ui STATIC ${HR_CAREER_UI_SOURCES})
target_include_directories(hr_career_ui PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_career_ui PUBLIC hr_ui hr_game hr_save hr_core
    PRIVATE hr_devtools nlohmann_json::nlohmann_json)
if(TARGET hr_race)
    target_link_libraries(hr_career_ui PUBLIC hr_race)
endif()
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_career_ui)
