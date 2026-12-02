# Several agents add parsers here: every *.cpp in this directory is part of hr_formats.
file(GLOB HR_FORMATS_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(hr_formats STATIC ${HR_FORMATS_SOURCES})
target_include_directories(hr_formats PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_formats PUBLIC hr_core glm::glm)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_formats)
