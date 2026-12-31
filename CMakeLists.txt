cmake_minimum_required(VERSION 3.20)

project(ps5_torrent_client
    VERSION 0.1.0
    DESCRIPTION "PS5 homebrew torrent client"
    LANGUAGES CXX
)

option(PS5TC_BUILD_TESTS "Build portable unit tests" ON)

add_library(ps5tc_core
    src/torrent/torrent_manager.cpp
)

target_include_directories(ps5tc_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(ps5tc_core PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(ps5tc_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(ps5tc_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ps5-torrent-client
    src/app/main.cpp
)
target_link_libraries(ps5-torrent-client PRIVATE ps5tc_core)

if(PS5TC_BUILD_TESTS)
    enable_testing()
    add_executable(ps5tc_core_tests
        tests/test_torrent_manager.cpp
    )
    target_link_libraries(ps5tc_core_tests PRIVATE ps5tc_core)
    add_test(NAME ps5tc_core_tests COMMAND ps5tc_core_tests)
endif()
