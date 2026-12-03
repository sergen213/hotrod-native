# hr_net: native LAN multiplayer (discovery, host/join session, original message set, MP race glue).
add_library(hr_net STATIC
    protocol.cpp
    session.cpp
    mp_race.cpp
    race_link.cpp)
target_include_directories(hr_net PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_net PUBLIC hr_physics PRIVATE hr_core)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_net)
if(WIN32)
    target_link_libraries(hr_net PRIVATE ws2_32 iphlpapi)
endif()
