cmake_minimum_required(VERSION 3.15)
project(FuseBotsServer C)

# The Linux server.  It needs peertalk-hub's library: -DHUB_DIR=, else fetched.
if(NOT DEFINED HUB_DIR)
    include(FetchContent)
    FetchContent_Declare(peertalk_hub GIT_TAG 852a077ddf5ad5be82606bb0fd8eef740e69dd67
        GIT_REPOSITORY https://github.com/matthewdeaves/peertalk-hub.git
        SOURCE_SUBDIR lib)
    FetchContent_MakeAvailable(peertalk_hub)
    set(HUB_DIR ${peertalk_hub_SOURCE_DIR})
endif()

set(G ${CMAKE_CURRENT_SOURCE_DIR}/..)
file(STRINGS ${G}/VERSION GAME_VERSION LIMIT_COUNT 1)
# The rules are the game's own: the "rules" layer of src/SOURCES, unchanged.
file(STRINGS ${G}/src/SOURCES lines REGEX "^rules +both ")
set(RULES)
foreach(line ${lines})
    string(REGEX REPLACE "^rules +both +" "${G}/src/" file "${line}")
    list(APPEND RULES ${file})
endforeach()

add_executable(fusebots-server server.c ${RULES} ${HUB_DIR}/lib/pts.c)
target_include_directories(fusebots-server PRIVATE ${G}/include ${HUB_DIR}/lib)
target_compile_definitions(fusebots-server PRIVATE GAME_VERSION="${GAME_VERSION}")
set_property(TARGET fusebots-server PROPERTY C_STANDARD 99)
target_compile_options(fusebots-server PRIVATE -Wall -Wextra -Werror -O2)

# Test players (the game's own net.c and rules on the real PeerTalk library),
# the hub, and the test of the server with them (test.sh):
# -DSERVER_TESTS=ON -DPEERTALK_DIR= -DCLOG_DIR=
option(SERVER_TESTS "Build the test player" OFF)
if(SERVER_TESTS)
    add_executable(player player.c ${G}/src/net.c ${G}/src/text.c ${RULES}
        ${PEERTALK_DIR}/src/core/pt_core.c
        ${PEERTALK_DIR}/src/core/pt_discovery.c
        ${PEERTALK_DIR}/src/core/pt_memory.c
        ${PEERTALK_DIR}/src/core/pt_messaging.c
        ${PEERTALK_DIR}/src/platform/posix/pt_posix.c
        ${CLOG_DIR}/src/clog_posix.c)
    target_include_directories(player PRIVATE ${G}/include
        ${PEERTALK_DIR}/include ${PEERTALK_DIR}/src/core
        ${CLOG_DIR}/include ${CLOG_DIR}/src)
    target_compile_definitions(player PRIVATE BT_POSIX PT_PLATFORM_POSIX)
    set_property(TARGET player PROPERTY C_STANDARD 99)

    add_subdirectory(${HUB_DIR} hub)
    enable_testing()
    # the unit file, as systemd reads it (the hub's own test of its unit)
    add_test(NAME unit_file COMMAND ${HUB_DIR}/tests/unit.sh
        ${CMAKE_CURRENT_BINARY_DIR}/fusebots-server
        ${CMAKE_CURRENT_SOURCE_DIR}/fusebots-server.service
        ${HUB_DIR}/systemd/peertalk-hub.service
        ${CMAKE_CURRENT_BINARY_DIR}/hub/peertalk-hub)
    set_tests_properties(unit_file PROPERTIES TIMEOUT 300)
    add_executable(test_server test_server.c ${HUB_DIR}/tests/lan.c)
    target_include_directories(test_server PRIVATE ${HUB_DIR}/tests)
    target_compile_definitions(test_server PRIVATE
        BIN="${CMAKE_CURRENT_BINARY_DIR}")
    set_property(TARGET test_server PROPERTY C_STANDARD 99)
    target_compile_options(test_server PRIVATE -Wall -Wextra -Werror)
    add_test(NAME a_match_with_the_server COMMAND test_server)
    set_tests_properties(a_match_with_the_server PROPERTIES TIMEOUT 1800)
endif()

install(TARGETS fusebots-server RUNTIME DESTINATION bin)
install(FILES fusebots-server.service DESTINATION systemd)
