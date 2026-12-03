find_package(GTest QUIET)
if(NOT GTest_FOUND) # e.g. the Windows cross build
    include(FetchContent)
    FetchContent_Declare(googletest URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    set_target_properties(gtest gtest_main PROPERTIES COMPILE_OPTIONS -w)
endif()
# Every tests/unit/*.cpp compiles into hr_unit_tests; link targets via HR_TEST_LIBS set by modules.
file(GLOB_RECURSE HR_UNIT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/unit/*.cpp)
get_property(HR_TEST_LIBS GLOBAL PROPERTY HR_TEST_LIBS)
if(HR_UNIT_SOURCES)
    add_executable(hr_unit_tests ${HR_UNIT_SOURCES})
    target_link_libraries(hr_unit_tests PRIVATE GTest::gtest_main ZLIB::ZLIB ${HR_TEST_LIBS})
    target_compile_definitions(hr_unit_tests PRIVATE HR_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    include(GoogleTest)
    # Tests locate the original game via $HR_GAME_DIR, else this default (skip when absent).
    target_compile_definitions(hr_unit_tests PRIVATE HR_DEFAULT_GAME_DIR="${PROJECT_SOURCE_DIR}/_orig/game")
    # Cross builds list tests at ctest time (through Wine), not while building.
    if(CMAKE_CROSSCOMPILING)
        gtest_discover_tests(hr_unit_tests DISCOVERY_TIMEOUT 60 DISCOVERY_MODE PRE_TEST)
    else()
        gtest_discover_tests(hr_unit_tests DISCOVERY_TIMEOUT 60)
    endif()
endif()
# Self-test scenarios (JSON) run through the real executable.
file(GLOB HR_SELFTESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/selftest/*.json)
if(DEFINED ENV{HR_GAME_DIR})
    set(HR_SELFTEST_GAME_DIR $ENV{HR_GAME_DIR})
else()
    set(HR_SELFTEST_GAME_DIR ${PROJECT_SOURCE_DIR}/_orig/game)
endif()
if(TARGET hotrod)
    foreach(t ${HR_SELFTESTS})
        get_filename_component(n ${t} NAME_WE)
        add_test(NAME selftest.${n} COMMAND hotrod --self-test ${t})
        # hotrod --self-test exits 77 when the original game data is absent (CI).
        set_tests_properties(selftest.${n} PROPERTIES LABELS selftest SKIP_RETURN_CODE 77
            ENVIRONMENT "HR_GAME_DIR=${HR_SELFTEST_GAME_DIR}")
        if(n MATCHES "^net_") # multiplayer self-tests share the fixed game port 47630
            set_tests_properties(selftest.${n} PROPERTIES RESOURCE_LOCK hr_net_port)
        endif()
    endforeach()
endif()
