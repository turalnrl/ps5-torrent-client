cmake_minimum_required(VERSION 3.20)

project(ps5_torrent_client
    VERSION 0.2.0
    DESCRIPTION "PS5 homebrew torrent client"
    LANGUAGES C CXX
)

option(PS5TC_BUILD_TESTS "Build portable unit tests" ON)
option(PS5TC_WITH_TRANSMISSION_RPC "Build the Transmission 4.1+ JSON-RPC client" OFF)
option(PS5TC_WITH_CURL_TRACKER "Build the desktop libcurl HTTP(S) tracker transport" OFF)
option(PS5TC_WITH_TRANSMISSION_INTEGRATION_TESTS "Build opt-in tests against a running Transmission 4.1+ daemon" OFF)

# Portable C BitTorrent core: deliberately independent of C++ and external libraries.
add_library(ps5tc_bittorrent STATIC
    src/bittorrent/metainfo.c
    src/bittorrent/magnet.c
    src/bittorrent/tracker_http.c
    src/bittorrent/tracker_transport.c
    src/bittorrent/peer_wire.c
    src/bittorrent/peer_transport.c
    src/bittorrent/peer_message.c
    src/bittorrent/peer_extension.c
    src/bittorrent/metadata_assembler.c
    src/bittorrent/metadata_download.c
    src/bittorrent/peer_session.c
    src/bittorrent/piece_assembler.c
    src/bittorrent/storage_layout.c
    src/bittorrent/storage_write.c
    src/bittorrent/request_scheduler.c
    src/bittorrent/piece_pipeline.c
    src/bittorrent/peer_stream.c
    src/bittorrent/peer_coordinator.c
    src/bittorrent/peer_pool.c
    src/bittorrent/peer_runtime.c
    src/bittorrent/download_session.c
)
target_include_directories(ps5tc_bittorrent PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/bittorrent
)

# POSIX/BSD socket adapter used by the PS5 native-title platform layer.
# It is also compiled by host CI so its socket lifecycle can be exercised.
if(UNIX)
    add_library(ps5tc_ps5_platform STATIC
        platform/ps5/peer_socket_posix.c
    )
    target_include_directories(ps5tc_ps5_platform PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/platform/ps5
    )
    target_link_libraries(ps5tc_ps5_platform PUBLIC ps5tc_bittorrent)
    if(NOT MSVC)
        target_compile_options(ps5tc_ps5_platform PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

# Secure rooted POSIX filesystem adapter for the PS5 native-title platform.
if(UNIX)
    add_library(ps5tc_ps5_storage_platform STATIC
        platform/ps5/ps5_storage_posix.c
    )
    target_include_directories(ps5tc_ps5_storage_platform PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/platform/ps5
    )
    target_link_libraries(ps5tc_ps5_storage_platform PUBLIC ps5tc_bittorrent)
    if(NOT MSVC)
        target_compile_options(ps5tc_ps5_storage_platform PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
if(MSVC)
    target_compile_options(ps5tc_bittorrent PRIVATE /W4)
else()
    target_compile_options(ps5tc_bittorrent PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(ps5tc_core
    src/torrent/torrent_manager.cpp
)
target_include_directories(ps5tc_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(ps5tc_core PUBLIC cxx_std_17)

if(PS5TC_WITH_TRANSMISSION_RPC OR PS5TC_WITH_CURL_TRACKER)
    find_package(CURL REQUIRED)
    target_link_libraries(ps5tc_core PUBLIC CURL::libcurl)
endif()

if(PS5TC_WITH_CURL_TRACKER)
    target_sources(ps5tc_core PRIVATE src/bittorrent/tracker_curl.cpp)
    target_compile_definitions(ps5tc_core PUBLIC PS5TC_WITH_CURL_TRACKER=1)
endif()

if(PS5TC_WITH_TRANSMISSION_RPC)
    find_package(nlohmann_json 3.11 REQUIRED)
    target_sources(ps5tc_core PRIVATE
        src/torrent/transmission_rpc_client.cpp
        src/torrent/transmission_engine.cpp
    )
    target_link_libraries(ps5tc_core PUBLIC nlohmann_json::nlohmann_json)
    target_compile_definitions(ps5tc_core PUBLIC PS5TC_WITH_TRANSMISSION_RPC=1)
endif()

if(MSVC)
    target_compile_options(ps5tc_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(ps5tc_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ps5-torrent-client
    src/app/main.cpp
)
target_link_libraries(ps5-torrent-client PRIVATE ps5tc_core)

if(UNIX AND PS5TC_WITH_TRANSMISSION_RPC)
    target_sources(ps5-torrent-client PRIVATE src/http/http_server.cpp)
    target_compile_definitions(ps5-torrent-client PRIVATE PS5TC_WITH_HTTP_SERVER=1)
endif()

if(PS5TC_WITH_TRANSMISSION_INTEGRATION_TESTS AND
   (NOT PS5TC_BUILD_TESTS OR NOT PS5TC_WITH_TRANSMISSION_RPC))
    message(FATAL_ERROR "Transmission integration tests require PS5TC_BUILD_TESTS=ON and PS5TC_WITH_TRANSMISSION_RPC=ON")
endif()

if(PS5TC_BUILD_TESTS)
    enable_testing()

if(PS5TC_WITH_TRANSMISSION_RPC)
    add_executable(ps5tc_transmission_engine_tests tests/test_transmission_engine.cpp)
    target_link_libraries(ps5tc_transmission_engine_tests PRIVATE ps5tc_core)
    add_test(NAME ps5tc_transmission_engine_tests COMMAND ps5tc_transmission_engine_tests)
endif()

if(PS5TC_WITH_TRANSMISSION_INTEGRATION_TESTS)
    add_executable(ps5tc_transmission_integration_tests
        tests/integration/test_transmission_rpc_integration.cpp
    )
    target_link_libraries(ps5tc_transmission_integration_tests PRIVATE ps5tc_core)
    add_test(NAME ps5tc_transmission_integration_tests
             COMMAND ps5tc_transmission_integration_tests)
    set_tests_properties(ps5tc_transmission_integration_tests PROPERTIES LABELS "integration")
endif()

    add_executable(ps5tc_core_tests tests/test_torrent_manager.cpp)
    target_link_libraries(ps5tc_core_tests PRIVATE ps5tc_core)
    add_test(NAME ps5tc_core_tests COMMAND ps5tc_core_tests)

    add_executable(ps5tc_metainfo_tests tests/test_metainfo.c)
    target_link_libraries(ps5tc_metainfo_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_metainfo_tests COMMAND ps5tc_metainfo_tests)

    add_executable(ps5tc_magnet_tests tests/test_magnet.c)
    target_link_libraries(ps5tc_magnet_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_magnet_tests COMMAND ps5tc_magnet_tests)

    add_executable(ps5tc_tracker_http_tests tests/test_tracker_http.c)
    target_link_libraries(ps5tc_tracker_http_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_tracker_http_tests COMMAND ps5tc_tracker_http_tests)

    add_executable(ps5tc_tracker_transport_tests tests/test_tracker_transport.c)
    target_link_libraries(ps5tc_tracker_transport_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_tracker_transport_tests COMMAND ps5tc_tracker_transport_tests)

    add_executable(ps5tc_peer_wire_tests tests/test_peer_wire.c)
    target_link_libraries(ps5tc_peer_wire_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_wire_tests COMMAND ps5tc_peer_wire_tests)

    add_executable(ps5tc_peer_transport_tests tests/test_peer_transport.c)
    target_link_libraries(ps5tc_peer_transport_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_transport_tests COMMAND ps5tc_peer_transport_tests)

    add_executable(ps5tc_peer_message_tests tests/test_peer_message.c)
    target_link_libraries(ps5tc_peer_message_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_message_tests COMMAND ps5tc_peer_message_tests)

    add_executable(ps5tc_peer_extension_tests tests/test_peer_extension.c)
    target_link_libraries(ps5tc_peer_extension_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_extension_tests COMMAND ps5tc_peer_extension_tests)

    add_executable(ps5tc_metadata_assembler_tests tests/test_metadata_assembler.c)
    target_link_libraries(ps5tc_metadata_assembler_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_metadata_assembler_tests COMMAND ps5tc_metadata_assembler_tests)

    add_executable(ps5tc_metadata_download_tests tests/test_metadata_download.c)
    target_link_libraries(ps5tc_metadata_download_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_metadata_download_tests COMMAND ps5tc_metadata_download_tests)

    add_executable(ps5tc_peer_session_tests tests/test_peer_session.c)
    target_link_libraries(ps5tc_peer_session_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_session_tests COMMAND ps5tc_peer_session_tests)

    add_executable(ps5tc_piece_assembler_tests tests/test_piece_assembler.c)
    target_link_libraries(ps5tc_piece_assembler_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_piece_assembler_tests COMMAND ps5tc_piece_assembler_tests)

    add_executable(ps5tc_storage_layout_tests tests/test_storage_layout.c)
    target_link_libraries(ps5tc_storage_layout_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_storage_layout_tests COMMAND ps5tc_storage_layout_tests)

    add_executable(ps5tc_storage_write_tests tests/test_storage_write.c)
    target_link_libraries(ps5tc_storage_write_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_storage_write_tests COMMAND ps5tc_storage_write_tests)

    add_executable(ps5tc_request_scheduler_tests tests/test_request_scheduler.c)
    target_link_libraries(ps5tc_request_scheduler_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_request_scheduler_tests COMMAND ps5tc_request_scheduler_tests)

    add_executable(ps5tc_piece_pipeline_tests tests/test_piece_pipeline.c)
    target_link_libraries(ps5tc_piece_pipeline_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_piece_pipeline_tests COMMAND ps5tc_piece_pipeline_tests)

    add_executable(ps5tc_peer_stream_tests tests/test_peer_stream.c)
    target_link_libraries(ps5tc_peer_stream_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_stream_tests COMMAND ps5tc_peer_stream_tests)

    add_executable(ps5tc_peer_coordinator_tests tests/test_peer_coordinator.c)
    target_link_libraries(ps5tc_peer_coordinator_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_coordinator_tests COMMAND ps5tc_peer_coordinator_tests)

    add_executable(ps5tc_peer_connection_coordinator_tests
        tests/test_peer_connection_coordinator.c)
    target_link_libraries(ps5tc_peer_connection_coordinator_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_connection_coordinator_tests
             COMMAND ps5tc_peer_connection_coordinator_tests)

    add_executable(ps5tc_peer_group_tests tests/test_peer_group.c)
    target_link_libraries(ps5tc_peer_group_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_group_tests COMMAND ps5tc_peer_group_tests)

    add_executable(ps5tc_peer_pool_tests tests/test_peer_pool.c)
    target_link_libraries(ps5tc_peer_pool_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_pool_tests COMMAND ps5tc_peer_pool_tests)

    add_executable(ps5tc_peer_runtime_tests tests/test_peer_runtime.c)
    target_link_libraries(ps5tc_peer_runtime_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_peer_runtime_tests COMMAND ps5tc_peer_runtime_tests)

    add_executable(ps5tc_download_session_tests tests/test_download_session.c)
    target_link_libraries(ps5tc_download_session_tests PRIVATE ps5tc_bittorrent)
    add_test(NAME ps5tc_download_session_tests COMMAND ps5tc_download_session_tests)

    if(UNIX)
        add_executable(ps5tc_ps5_storage_posix_tests
            tests/test_ps5_storage_posix.c
        )
        target_link_libraries(ps5tc_ps5_storage_posix_tests PRIVATE
            ps5tc_ps5_storage_platform
        )
        add_test(NAME ps5tc_ps5_storage_posix_tests
                 COMMAND ps5tc_ps5_storage_posix_tests)
    endif()

    # Host-side smoke test only; this does not test PS5 runtime compatibility.
    if(UNIX)
        find_package(Threads REQUIRED)
        add_executable(ps5tc_ps5_peer_socket_posix_tests
            tests/test_ps5_peer_socket_posix.c
        )
        target_link_libraries(ps5tc_ps5_peer_socket_posix_tests PRIVATE
            ps5tc_ps5_platform Threads::Threads
        )
        add_test(NAME ps5tc_ps5_peer_socket_posix_tests
                 COMMAND ps5tc_ps5_peer_socket_posix_tests)
    endif()

    add_executable(ps5tc_ps5_native_probe_test
        tests/test_ps5_native_entry.c
        platform/ps5/native_main.c
    )
    target_compile_definitions(ps5tc_ps5_native_probe_test PRIVATE
        PS5TC_NATIVE_ENTRY_TEST=1
    )
    add_test(NAME ps5tc_ps5_native_probe_test COMMAND ps5tc_ps5_native_probe_test)

    if(UNIX)
        add_executable(ps5tc_ps5_tracker_http_tests
            tests/test_ps5_tracker_http.c
            platform/ps5/tracker_http_posix.c
        )
        target_include_directories(ps5tc_ps5_tracker_http_tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/src
        )
        target_link_libraries(ps5tc_ps5_tracker_http_tests PRIVATE Threads::Threads)
        add_test(NAME ps5tc_ps5_tracker_http_tests COMMAND ps5tc_ps5_tracker_http_tests)
    endif()

    if(UNIX AND PS5TC_WITH_CURL_TRACKER)
        add_executable(ps5tc_tracker_curl_tests tests/test_tracker_curl.cpp)
        target_link_libraries(ps5tc_tracker_curl_tests PRIVATE ps5tc_core Threads::Threads)
        add_test(NAME ps5tc_tracker_curl_tests COMMAND ps5tc_tracker_curl_tests)
    endif()

    if(UNIX AND PS5TC_WITH_TRANSMISSION_RPC)
        add_executable(ps5tc_http_server_tests
            tests/test_http_server.cpp
            src/http/http_server.cpp
        )
        target_link_libraries(ps5tc_http_server_tests PRIVATE ps5tc_core Threads::Threads)
        add_test(NAME ps5tc_http_server_tests COMMAND ps5tc_http_server_tests)
    endif()
endif()
