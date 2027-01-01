cmake_minimum_required(VERSION 3.15)
project(FuseBots C)

include(FetchContent)

# Detect platform
if(CMAKE_SYSTEM_NAME MATCHES "Retro68")
    set(BT_PLATFORM "68K")
    # PT_PLATFORM is set via -DPT_PLATFORM=OT or -DPT_PLATFORM=MACTCP
    if(NOT DEFINED PT_PLATFORM)
        set(PT_PLATFORM "MACTCP")
    endif()
elseif(CMAKE_SYSTEM_NAME MATCHES "RetroPPC")
    set(BT_PLATFORM "PPC")
    # PT_PLATFORM is set via -DPT_PLATFORM=OT or -DPT_PLATFORM=MACTCP
    if(NOT DEFINED PT_PLATFORM)
        set(PT_PLATFORM "OT")
    endif()
else()
    set(BT_PLATFORM "HOST")     # the SDL game and the tests: cmake/host.cmake
    set(PT_PLATFORM "POSIX")
endif()

# GCC 16.1's -O2 has a pass that writes to wrong addresses on a 68000. Here, so
# that the libraries are built without it too.
if(BT_PLATFORM STREQUAL "68K")
    add_compile_options($<$<COMPILE_LANGUAGE:C>:-fno-fold-mem-offsets>)
endif()

message(STATUS "FuseBots platform: ${BT_PLATFORM}, PT_PLATFORM: ${PT_PLATFORM}")

if(NOT DEFINED GAMEKIT_DIR AND DEFINED ENV{GAMEKIT_DIR})
    set(GAMEKIT_DIR "$ENV{GAMEKIT_DIR}" CACHE PATH "a local GameKit")
endif()

# Before the libraries are added, for them too
if(BT_PLATFORM STREQUAL "HOST" AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_C_FLAGS MATCHES "-O")
    set(CMAKE_C_FLAGS_DEBUG "")
    add_compile_options(-O2)
endif()

# --- clog dependency ---
# Use local dir if provided, otherwise fetch from GitHub
if(NOT DEFINED CLOG_DIR AND DEFINED ENV{CLOG_DIR})
    set(CLOG_DIR "$ENV{CLOG_DIR}")
endif()

if(DEFINED CLOG_DIR)
    message(STATUS "Using local clog: ${CLOG_DIR}")
    set(CLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CLOG_DIR} ${CMAKE_BINARY_DIR}/clog)
else()
    message(STATUS "Fetching clog from GitHub")
    FetchContent_Declare(clog
        GIT_REPOSITORY https://github.com/matthewdeaves/clog.git
        GIT_TAG        v1.7.4
        GIT_SHALLOW    TRUE
    )
    set(CLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(clog)
endif()

# --- peertalk dependency ---
# Use local dir if provided, otherwise fetch from GitHub
if(NOT DEFINED PEERTALK_DIR AND DEFINED ENV{PEERTALK_DIR})
    set(PEERTALK_DIR "$ENV{PEERTALK_DIR}")
endif()

set(PEERTALK_BUILD_TESTS OFF CACHE BOOL "" FORCE)

if(DEFINED PEERTALK_DIR)
    message(STATUS "Using local peertalk: ${PEERTALK_DIR}")
    add_subdirectory(${PEERTALK_DIR} ${CMAKE_BINARY_DIR}/peertalk)
else()
    message(STATUS "Fetching peertalk from GitHub")
    FetchContent_Declare(peertalk
        GIT_REPOSITORY https://github.com/matthewdeaves/peertalk.git
        # the commit that becomes v2.0.0: that tag goes here
        GIT_TAG        4e785a2c8f6266b2fb791793a5fdd745edabe870
    )
    FetchContent_MakeAvailable(peertalk)
endif()

# --- GameKit ---
# What our games share: cells and copies, the font, clock, files, whole screen.
# its SDL part only where the SDL game is built: cmake/host.cmake
find_package(PkgConfig)
if(PKG_CONFIG_FOUND AND BT_PLATFORM STREQUAL "HOST")
    pkg_check_modules(SDL2 IMPORTED_TARGET sdl2)
endif()
set(GAMEKIT_SDL "${SDL2_FOUND}" CACHE BOOL "" FORCE)

if(DEFINED GAMEKIT_DIR)
    message(STATUS "Using local gamekit: ${GAMEKIT_DIR}")
    add_subdirectory(${GAMEKIT_DIR} ${CMAKE_BINARY_DIR}/gamekit)
    set(gamekit_SOURCE_DIR ${GAMEKIT_DIR})
else()
    message(STATUS "Fetching gamekit from GitHub")
    FetchContent_Declare(gamekit
        GIT_REPOSITORY https://github.com/matthewdeaves/gamekit.git
        GIT_TAG        f5c5b4e1db7b98c8186d47342fb894f82ab19758
    )
    FetchContent_MakeAvailable(gamekit)
endif()
gk_music(BT_MUSIC resources/music)      # and music.h in ${BT_MUSIC_DIR}
include(cmake/sources.cmake)

# Debug logging toggle (default ON; set -DFUSEBOTS_DEBUG=OFF for release)
option(FUSEBOTS_DEBUG "Enable clog debug logging" ON)

# Also broadcast the log to the network, to watch a machine live. It slows
# every slow Mac that hears it.
option(FUSEBOTS_NETLOG "Broadcast the log to the network" OFF)

# The timing build: a benchmark that runs by itself at launch (bench.c)
option(FUSEBOTS_PROFILE "Benchmark and frame timing build" OFF)
if(FUSEBOTS_PROFILE AND NOT FUSEBOTS_DEBUG)
    message(FATAL_ERROR "FUSEBOTS_PROFILE needs FUSEBOTS_DEBUG=ON")
endif()

# The unattended build: plays one match by itself, then quits (the words of
# BT_AUTOPLAY in screens.c), so machines without an environment can be tested
set(FUSEBOTS_AUTOPLAY "" CACHE STRING "Unattended match, e.g. machines=3,bots=1,bestof=3")

# The build for pictures: goes to the moment that the file "FuseBots Shot" says
option(FUSEBOTS_SHOTS "Show one moment and stand still (shot_mac.c)" OFF)

if(BT_PLATFORM STREQUAL "HOST")
    include(cmake/host.cmake)
    return()
endif()

# Compiler flags: C89 with warnings (no -pedantic due to clog variadic macros)
# -fwrapv: the clock of a Mac on for 414 days runs over, and differences of it
# must stay right (tests/test_sim.c, wrapped)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=c89 -fwrapv -Wall -Wextra -Werror=implicit-function-declaration -Werror=incompatible-pointer-types -O2")

set(BT_BUILDS both classic)
if(FUSEBOTS_PROFILE AND FUSEBOTS_AUTOPLAY)
    list(APPEND BT_BUILDS match)    # timing of a real match
elseif(FUSEBOTS_PROFILE)
    list(APPEND BT_BUILDS timing)   # timing and the benchmark
endif()
if(FUSEBOTS_SHOTS)
    list(APPEND BT_BUILDS shots)
endif()
bt_sources(GAME_SOURCES BUILDS ${BT_BUILDS})
if(FUSEBOTS_SHOTS)
    list(APPEND GAME_SOURCES src/shot.c)
    set_source_files_properties(src/shot.c PROPERTIES
                                INCLUDE_DIRECTORIES ${BT_LAYER_backends})
endif()
# each file sees the headers of its layer only
foreach(layer rules network screens backends main)
    bt_sources(files LAYER ${layer} BUILDS ${BT_BUILDS})
    set_source_files_properties(${files} PROPERTIES
                                INCLUDE_DIRECTORIES ${BT_LAYER_${layer}})
endforeach()
set_source_files_properties(src/sound_mac.c PROPERTIES
                            INCLUDE_DIRECTORIES "${BT_LAYER_backends};${BT_MUSIC_DIR}")

# The rules, and what lists and draws a frame, run many times a second: on a
# 68000 -O3 takes a further tenth off the rules for 13K of code, and 2% off a
# busy frame for 19K more. session.c would double in size and gains nothing;
# nor do frameplan.c and blit1.c, whose loops are written out already.
set_source_files_properties(src/round.c src/bot.c src/raycast.c
    src/screen_game.c src/anim.c src/nearmiss.c src/renderer.c
    PROPERTIES COMPILE_OPTIONS "-O3")
# What waits for a key or runs once is made small: it stays in memory.
set_source_files_properties(src/screen_lobby.c src/screen_menu.c src/page_help.c
    src/page_keys.c src/ui.c src/layout.c src/keys.c src/evening.c src/choices.c
    src/main.c src/session.c src/tally.c src/matchstat.c src/net.c src/sound_mac.c
    src/screens.c src/tips.c src/sndres.c src/screen_loading.c
    PROPERTIES COMPILE_OPTIONS "-Os")

# Resource files. The art and sound files are generated (tools/art); the game
# draws shapes and stays silent for whatever is not there. One application
# serves both tiers: a Mac SE loads only the 1-bit art and the 11 kHz sounds.
# FUSEBOTS_SE_ONLY leaves the colour art and 22 kHz sounds and the music out of the file.
option(FUSEBOTS_SE_ONLY "Build without the colour-tier resources" OFF)

# The version is in one place, the file VERSION, like 2.0.0. 'vers' wants it
# as binary-coded decimal, then "released", then two Pascal strings.
file(STRINGS VERSION BT_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
if(NOT BT_VERSION MATCHES "^([0-9])\\.([0-9])\\.([0-9])$")
    message(FATAL_ERROR "VERSION must be like 2.0.0, not '${BT_VERSION}'")
endif()
set(BT_VERS_HEX "0${CMAKE_MATCH_1}${CMAKE_MATCH_2}${CMAKE_MATCH_3}80000000")
function(bt_pascal_hex TEXT OUT)
    string(LENGTH "${TEXT}" BT_N)
    math(EXPR BT_N "${BT_N}" OUTPUT_FORMAT HEXADECIMAL)
    string(REPLACE "0x" "0" BT_N "${BT_N}")
    string(REGEX REPLACE "^0(..)$" "\\1" BT_N "${BT_N}")
    string(HEX "${TEXT}" BT_H)
    set(${OUT} "${BT_N}${BT_H}" PARENT_SCOPE)
endfunction()
bt_pascal_hex("${BT_VERSION}" BT_SHORT_HEX)
# what Get Info shows, the 1-bit Finder from the signature resource
bt_pascal_hex("FuseBots ${BT_VERSION}, needs 2 MB" BT_LONG_HEX)
string(APPEND BT_VERS_HEX "${BT_SHORT_HEX}${BT_LONG_HEX}")
configure_file(resources/fusebots_version.r.in fusebots_version.r @ONLY)

# The README and the licence travel in every copy of the program, a MacBinary
# file having no room beside it: as text a Mac can read, lines ending in CR.
file(READ resources/README-CLASSIC.txt BT_TEXT)
string(REPLACE "@VERSION@" "${BT_VERSION}" BT_TEXT "${BT_TEXT}")
string(REPLACE "\n" "\r" BT_TEXT "${BT_TEXT}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/README "${BT_TEXT}")
file(READ LICENSE BT_TEXT)
string(REPLACE "\n" "\r" BT_TEXT "${BT_TEXT}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/LICENSE "${BT_TEXT}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/fusebots_text.r
    "data 'TEXT' (128, \"README\", purgeable) { $$read(\"${CMAKE_CURRENT_BINARY_DIR}/README\") };\n"
    "data 'TEXT' (129, \"LICENSE\", purgeable) { $$read(\"${CMAKE_CURRENT_BINARY_DIR}/LICENSE\") };\n")

set(GAME_RESOURCES
    resources/fusebots.r
    ${CMAKE_CURRENT_BINARY_DIR}/fusebots_text.r
    ${CMAKE_CURRENT_BINARY_DIR}/fusebots_version.r
    resources/fusebots_size.r
)
set(BT_ART fusebots_art_se fusebots_snd_se)
if(NOT FUSEBOTS_SE_ONLY)
    list(APPEND BT_ART fusebots_art_colour fusebots_snd)
    list(APPEND GAME_RESOURCES ${BT_MUSIC})
endif()
foreach(BT_RSRC ${BT_ART})
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/${BT_RSRC}.r)
        list(APPEND GAME_RESOURCES resources/${BT_RSRC}.r)
    else()
        message(STATUS "Not present yet: resources/${BT_RSRC}.r")
    endif()
endforeach()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/fusebots_icons.r)
    list(APPEND GAME_RESOURCES resources/fusebots_icons.r)
else()
    list(APPEND GAME_RESOURCES resources/fusebots_icon_placeholder.r)
endif()

# Build the application
add_application(FuseBots ${GAME_SOURCES} ${GAME_RESOURCES} CREATOR FUSB)

# The Finder shows the icon only with the bundle bit set, by a program for the
# computer that builds
find_program(BT_HOST_CC NAMES cc gcc clang REQUIRED NO_CMAKE_FIND_ROOT_PATH)
add_custom_target(FuseBots_bundle ALL
    COMMAND ${BT_HOST_CC} -o macfile ${CMAKE_CURRENT_SOURCE_DIR}/tools/macfile.c
    COMMAND ./macfile icon FuseBots.bin
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_dependencies(FuseBots_bundle FuseBots_APPL)

# When debug logging is OFF, strip all CLOG_* macros to ((void)0)
if(NOT FUSEBOTS_DEBUG)
    target_compile_definitions(FuseBots PRIVATE CLOG_STRIP)
endif()

if(FUSEBOTS_NETLOG)
    target_compile_definitions(FuseBots PRIVATE BT_NETLOG)
endif()

if(FUSEBOTS_PROFILE)
    target_compile_definitions(FuseBots PRIVATE BT_PROFILE)
endif()

if(FUSEBOTS_SHOTS)
    target_compile_definitions(FuseBots PRIVATE BT_SHOTS)
endif()

if(FUSEBOTS_AUTOPLAY)
    target_compile_definitions(FuseBots PRIVATE
        "BT_AUTOPLAY_TEXT=\"${FUSEBOTS_AUTOPLAY}\"")
endif()

# Link PeerTalk and clog targets (built from source as subdirectories)
# clog always linked — PeerTalk depends on it. CLOG_STRIP only strips
# FuseBots's own CLOG_* macro calls, not PeerTalk's internal logging.
# peertalk PUBLIC include dir propagates automatically; clog PUBLIC include
# dir propagates automatically.
target_link_libraries(FuseBots gk_core gk_platform peertalk clog)

# sprintf brings 20 K of code and tables for numbers with a fraction, which
# nothing here prints (the test no_fractions looks): newlib's own version for
# whole numbers takes its place.  And what nothing calls stays out: 41 K of the
# C library and the libraries here.
if(BT_PLATFORM STREQUAL "68K")
    target_link_options(FuseBots PRIVATE
        -Wl,--defsym=_svfprintf_r=_svfiprintf_r -Wl,--gc-sections)
endif()

# OT needs Open Transport libraries (peertalk links them PRIVATE,
# which doesn't propagate through static libs to consumers).
# Library names differ by architecture.
if(PT_PLATFORM STREQUAL "OT")
    if(BT_PLATFORM STREQUAL "68K")
        find_library(OT_APP_LIB OpenTransportApp)
        find_library(OT_LIB OpenTransport)
        find_library(OT_INET_LIB OpenTptInet)
    else()
        find_library(OT_APP_LIB OpenTransportAppPPC)
        find_library(OT_LIB OpenTransportLib)
        find_library(OT_INET_LIB OpenTptInternetLib)
    endif()
    foreach(LIB OT_APP_LIB OT_LIB OT_INET_LIB)
        if(${LIB})
            target_link_libraries(FuseBots ${${LIB}})
        endif()
    endforeach()
endif()

option(FUSEBOTS_TESTS "The 68k build's tests, for ctest" OFF)
if(FUSEBOTS_TESTS AND BT_PLATFORM STREQUAL "68K")
    enable_testing()
    include(cmake/on68000.cmake)
endif()
