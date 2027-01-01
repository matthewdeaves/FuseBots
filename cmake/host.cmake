# The SDL game, the tests and the checks, on any computer. CMakeLists.txt reads
# this for every build that is not for a classic Mac.
#
#   cmake -B build && cmake --build build && ctest --test-dir build
#   cmake --build build --target health
#
# Without SDL2 the game is left out and the tests still run.

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_C_FLAGS MATCHES "-O")
    set(CMAKE_C_FLAGS_DEBUG "")
    add_compile_options(-O2)
endif()

option(BT_NEED_SDL "Fail without SDL2 in place of building the tests only" OFF)
if(SDL2_FOUND)
    message(STATUS "SDL2 ${SDL2_VERSION}")
    # One target a layer, with only the headers it may use (sources.cmake).
    # gnu89 for the SDL headers.
    set(layers rules screens backends network main)
    foreach(layer ${layers})
        bt_sources(files LAYER ${layer} BUILDS both sdl)
        add_library(${layer} OBJECT ${files})
        target_include_directories(${layer} PRIVATE ${BT_LAYER_${layer}})
        target_compile_options(${layer} PRIVATE -std=gnu89 -Wall -Wextra
            -Werror=incompatible-pointer-types)
        target_compile_definitions(${layer} PRIVATE BT_POSIX PT_PLATFORM_POSIX
            $<$<BOOL:${FUSEBOTS_PROFILE}>:BT_PROFILE>)
    endforeach()
    foreach(layer screens backends network main)
        target_link_libraries(${layer} PRIVATE clog)
    endforeach()
    target_link_libraries(network PRIVATE gk_core peertalk)
    target_link_libraries(screens PRIVATE gk_core)
    target_link_libraries(backends PRIVATE gk_core PkgConfig::SDL2)
    target_link_libraries(main PRIVATE gk_platform PkgConfig::SDL2)

    set(objects)
    foreach(layer rules screens backends network)
        list(APPEND objects $<TARGET_OBJECTS:${layer}>)
    endforeach()
    add_executable(FuseBots $<TARGET_OBJECTS:main> ${objects})
    target_link_libraries(FuseBots PRIVATE gk_platform peertalk clog
                          PkgConfig::SDL2 m)

    # The game driven on an X server: tools/test-sdl.sh. Not in ctest, which
    # would have nothing to show it on.
    find_library(X11_LIB X11)
    if(X11_LIB)
        add_executable(sdl_drive EXCLUDE_FROM_ALL tests/sdl_drive.c
                       src/choices.c ${objects})
        target_include_directories(sdl_drive PRIVATE include)
        target_compile_options(sdl_drive PRIVATE -std=gnu89 -Wall -Wextra)
        target_compile_definitions(sdl_drive PRIVATE BT_POSIX PT_PLATFORM_POSIX)
        target_link_libraries(sdl_drive PRIVATE gk_platform peertalk clog
                              PkgConfig::SDL2 ${X11_LIB} m)
    endif()

    # The Mac OS X PowerPC build links SDL 2.0.3: any newer call must fail.
    if(EXISTS "${SDL203_INCLUDE}/SDL.h")
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/sdl203)
        file(CREATE_LINK ${SDL203_INCLUDE} ${CMAKE_BINARY_DIR}/sdl203/SDL2
             SYMBOLIC)
        bt_sources(files BUILDS sdl)
        add_library(sdl203_api OBJECT ${files})
        target_include_directories(sdl203_api PRIVATE include
            ${CMAKE_BINARY_DIR}/sdl203)
        target_compile_options(sdl203_api PRIVATE -std=gnu89
            -Werror=implicit-function-declaration)
        target_compile_definitions(sdl203_api PRIVATE BT_POSIX
                                   PT_PLATFORM_POSIX)
        target_include_directories(sdl203_api PRIVATE
            ${gamekit_SOURCE_DIR}/src/core ${gamekit_SOURCE_DIR}/src/platform)
        target_link_libraries(sdl203_api PRIVATE clog peertalk)
        message(STATUS "Checking the calls against SDL 2.0.3")
    else()
        message(STATUS "No SDL 2.0.3 headers (SDL203_INCLUDE): not checked")
    endif()
else()
    if(BT_NEED_SDL)
        message(FATAL_ERROR "SDL2 dev package and pkg-config needed")
    endif()
    message(STATUS "No SDL2: tests only")
endif()

# ---- Tests ----
enable_testing()

# What the SDL game paints over what, seen in its own pictures
if(SDL2_FOUND)
    add_executable(test_sdl_order tests/test_sdl_order.c src/choices.c
                   ${objects})
    target_include_directories(test_sdl_order PRIVATE include tests)
    target_compile_options(test_sdl_order PRIVATE -std=gnu89 -Wall -Wextra)
    target_compile_definitions(test_sdl_order PRIVATE BT_POSIX
                               PT_PLATFORM_POSIX)
    target_link_libraries(test_sdl_order PRIVATE gk_platform peertalk clog
                          PkgConfig::SDL2 m)
    add_test(NAME test_sdl_order COMMAND test_sdl_order)
    set_target_properties(test_sdl_order PROPERTIES TEST_LAUNCHER "")   # no rules
    set_tests_properties(test_sdl_order PROPERTIES TIMEOUT 120 ENVIRONMENT
        "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;BT_WINDOW=off;BT_RESOURCES=${CMAKE_SOURCE_DIR}/resources")
endif()

# How the tests and what they test are compiled: Toolbox types come from
# tests/host_mac_types.h.
function(bt_test_options NAME)
    target_include_directories(${NAME} PRIVATE tests include)
    target_compile_definitions(${NAME} PRIVATE BT_HOST_TEST
        $<$<BOOL:${CMAKE_TEST_LAUNCHER}>:BT_MUTANTS>)
    target_compile_options(${NAME} PRIVATE -std=c89 -Wall -Wextra
                           -Wno-unused-function)
    # a mutant that reads past an array stops there
    if(CMAKE_TEST_LAUNCHER)
        target_compile_options(${NAME} PRIVATE -fsanitize=bounds
                               -fsanitize-trap=bounds)
    endif()
endfunction()

# The rules are compiled once for all the tests that need the whole of them
set(RULES session.c round.c tally.c spark.c bot.c tilemap.c raycast.c movement.c
    net_wire.c)
list(TRANSFORM RULES PREPEND src/ OUTPUT_VARIABLE files)
add_library(tested_rules OBJECT ${files})
bt_test_options(tested_rules)

# A program in tests/ with the sources it exercises, or the word RULES
function(bt_program NAME)
    set(sources)
    foreach(file ${ARGN})
        if(file STREQUAL "RULES")
            list(APPEND sources $<TARGET_OBJECTS:tested_rules>)
        else()
            list(APPEND sources src/${file})
        endif()
    endforeach()
    add_executable(${NAME} tests/${NAME}.c ${sources})
    target_link_libraries(${NAME} PRIVATE gk_core)
    bt_test_options(${NAME})
endfunction()
function(bt_test NAME)
    bt_program(${NAME} ${ARGN})
    add_test(NAME ${NAME} COMMAND ${NAME})
endfunction()

bt_test(test_movement movement.c)
bt_test(test_layout layout.c)
bt_test(test_panel panel.c layout.c)
bt_test(test_sounds sounds.c)
bt_test(test_raycast raycast.c)
bt_test(test_net_wire net_wire.c)
bt_test(test_tilemap RULES)
bt_test(test_rules RULES)
bt_test(test_edge RULES)
bt_test(test_session RULES)
bt_test(test_split RULES)
bt_test(test_spark RULES)
bt_test(test_bot RULES)
bt_test(test_blit1 blit1.c frameplan.c sndres.c)
set_target_properties(test_blit1 PROPERTIES TEST_LAUNCHER "")   # five seconds
bt_test(test_blit8 blit8.c)
bt_test(test_frameplan frameplan.c)
# these write and read by hand: one word past the end is an error
include(CheckCSourceCompiles)
set(CMAKE_REQUIRED_FLAGS -fsanitize=address)
check_c_source_compiles("int main(void) { return 0; }" BT_ASAN)
unset(CMAKE_REQUIRED_FLAGS)
if(BT_ASAN AND NOT CMAKE_TEST_LAUNCHER)
    foreach(name test_blit1 test_blit8 test_frameplan)
        target_compile_options(${name} PRIVATE -fsanitize=address)
        target_link_options(${name} PRIVATE -fsanitize=address)
    endforeach()
endif()
bt_test(test_powerups RULES)
bt_test(test_tips tips.c RULES)
bt_test(test_keys keys.c)
bt_test(test_evening evening.c RULES)
bt_test(test_screens screens.c screen_loading.c screen_menu.c screen_lobby.c
    screen_game.c page_help.c page_keys.c ui.c layout.c tips.c keys.c evening.c
    panel.c sounds.c anim.c nearmiss.c poses.c RULES)
target_include_directories(test_screens BEFORE PRIVATE tests/toolbox)
target_compile_options(test_screens PRIVATE -Wno-unused-parameter)
bt_test(test_cases RULES)     # test_sim's small situations, no matches
# what a program prints against tests/budget.txt; built for another processor it
# needs its emulator, which ctest puts before a program of its own only
function(bt_budget KIND PROGRAM)
    add_test(NAME budget_${KIND} COMMAND sh -c
        "\"$@\" > ${KIND}.txt && ${CMAKE_CURRENT_SOURCE_DIR}/tools/budget.sh ${KIND} ${KIND}.txt"
        sh ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:${PROGRAM}>)
endfunction()
bt_budget(traffic test_cases)
bt_test(test_digest RULES)    # five of its matches, as numbers
bt_test(test_anim anim.c nearmiss.c poses.c)
# in parts that run side by side; the longest are started first
bt_program(test_sim RULES)
set(BT_SIM_SEEDS 800 CACHE STRING "Matches test_sim plays, in four parts")
set(BT_SIM_FUZZ 200000 CACHE STRING "Messages it fuzzes, in two parts")
set(BT_SIM_SERVED 300 CACHE STRING "Matches it plays with a server")
math(EXPR quarter "${BT_SIM_SEEDS} / 4")
math(EXPR half "${BT_SIM_FUZZ} / 2")
set(parts known "served 1 ${BT_SIM_SERVED}" "fuzz 99 ${half}" "fuzz 7 ${half}")
foreach(i RANGE 3)
    math(EXPR first "${i} * ${quarter} + 1")
    list(APPEND parts "matches ${first} ${quarter}")
endforeach()
if(CMAKE_TEST_LAUNCHER)     # every mutant runs the tests: not these
    set(parts)
endif()
if(parts)
    # with a long as short as a Mac's, whose clock runs over after 414 days
    add_executable(test_sim32 tests/test_sim.c ${files})
    bt_test_options(test_sim32)
    target_compile_options(test_sim32 PRIVATE -fwrapv -Wno-format -include
                           ${PROJECT_SOURCE_DIR}/tests/long32.h)
    add_test(NAME sim_clock_over COMMAND test_sim32 wrapped 1 100)
    set_tests_properties(sim_clock_over PROPERTIES COST 10)
endif()
foreach(part ${parts})
    string(REPLACE " " "_" name "sim_${part}")
    separate_arguments(part)
    add_test(NAME ${name} COMMAND test_sim ${part})
    set_tests_properties(${name} PROPERTIES COST 10)
endforeach()
# a classic file as it is, over the Toolbox stand-ins in toolbox/
bt_test(test_ticks platform_posix.c)
target_include_directories(test_ticks BEFORE PRIVATE tests/sdl)
bt_test(test_net net.c)
target_include_directories(test_net PRIVATE
    $<TARGET_PROPERTY:peertalk,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:clog,INTERFACE_INCLUDE_DIRECTORIES>)
bt_test(test_choices choices.c keys.c)
target_include_directories(test_choices PRIVATE
                           ${gamekit_SOURCE_DIR}/src/platform)
bt_test(test_input input.c keys.c)
target_include_directories(test_input BEFORE PRIVATE tests/toolbox)
bt_test(test_sound_mac sound_mac.c sounds.c sndres.c)
target_include_directories(test_sound_mac BEFORE PRIVATE tests/toolbox
                           ${gamekit_SOURCE_DIR}/tests/fake_mac
                           ${gamekit_SOURCE_DIR}/src/platform ${BT_MUSIC_DIR})
target_compile_definitions(test_sound_mac PRIVATE TOOLBOX_SOUND)
# a long at any even address, as on a 68000
target_compile_options(test_sound_mac PRIVATE -Wno-multichar -fno-sanitize=alignment)
# main.c of the classic builds; its Pascal strings are no C, so without warnings
set_source_files_properties(src/main.c PROPERTIES
                            COMPILE_OPTIONS "-Dmain=Mac_Main;-DCLOG_STRIP;-w")
bt_test(test_main_mac main.c)
target_sources(test_main_mac PRIVATE ${gamekit_SOURCE_DIR}/src/platform/mac/gk_leave.c)
target_include_directories(test_main_mac BEFORE PRIVATE tests/toolbox
                           ${gamekit_SOURCE_DIR}/tests/fake_mac
                           ${gamekit_SOURCE_DIR}/src/platform
                           ${gamekit_SOURCE_DIR}/src/platform/mac)
target_compile_definitions(test_main_mac PRIVATE TOOLBOX_MAIN)
target_compile_options(test_main_mac PRIVATE -Wno-multichar -Wno-unused-parameter)

# The art read back out of its resources; skipped where Pillow is missing
foreach(name test_art_resources test_png2pict)
    add_test(NAME ${name}
        COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/${name}.py)
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
endforeach()

add_test(NAME unused_macros COMMAND sh ${PROJECT_SOURCE_DIR}/tests/unused-macros.sh)
# The 68k build's sprintf knows whole numbers alone (CMakeLists.txt).
add_test(NAME no_fractions
    COMMAND sh -c "! grep -nE '\"[^\"]*%[-+ #0-9.*]*[lL]*[efgEFG][^\"]*\"' src/*.c include/*.h | grep -v '_sdl\\.c\\|posix'"
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
# Strings go through GameKit's gk_text.h, which knows how long they may be.
add_test(NAME no_bare_copies
    COMMAND sh -c "! grep -nE '(^|[^A-Za-z_])v?(strcpy|strcat|strncpy|strncat|sprintf)[(]' src/*.c include/*.h server/*.c"
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
# What include paths cannot say: these layers do not test for a platform.
bt_sources(shared LAYER rules BUILDS both)
bt_sources(files LAYER screens BUILDS both sdl)
add_test(NAME layers_no_platform
    COMMAND sh -c "! grep -nE '^ *# *(if|ifdef|ifndef|elif).*(BT_POSIX|BT_SDL|__APPLE__|__linux__|PT_PLATFORM|TARGET_API)' \"$@\""
            sh ${shared} ${files}
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})

# Run by hand (tests/Makefile): how rounds between bots go, between alike and
# unlike. lag: how late each machine shows the others' players, and by ctest how
# long a key takes to its bomb.
bt_program(balance RULES)
bt_program(lag RULES)
# skill.c includes bot.c itself, to give each robot a level of its own
set(others ${RULES})
list(REMOVE_ITEM others bot.c)
bt_program(skill ${others})
set_target_properties(balance skill PROPERTIES EXCLUDE_FROM_ALL ON)
bt_budget(lag lag)

add_test(NAME test_release COMMAND sh ${PROJECT_SOURCE_DIR}/tests/test_release.sh)

# The Mac file formats our packages need, and a test of it
add_executable(macfile tools/macfile.c)
target_compile_options(macfile PRIVATE -std=c89 -pedantic -Wall -Wextra)
if(NOT CMAKE_CROSSCOMPILING)
    add_test(NAME test_macfile COMMAND
        sh ${PROJECT_SOURCE_DIR}/tests/test_macfile.sh $<TARGET_FILE:macfile>)
    # one file and it ends: what it read goes with it
    set_tests_properties(test_macfile PROPERTIES
                         ENVIRONMENT ASAN_OPTIONS=detect_leaks=0)
endif()

# A test that hangs fails: the longest takes three minutes on a busy computer.
# Mutants have a limit of their own.
if(NOT CMAKE_TEST_LAUNCHER)
    get_property(tests DIRECTORY PROPERTY TESTS)
    set_tests_properties(${tests} PROPERTIES TIMEOUT 1800)
endif()

# ---- Health ----
# Function sizes (lizard: complexity 15, 80 lines, 7 parameters), dead code and
# other findings (cppcheck), clones of ten lines or more, renamed ones too
# (jscpd: none), the shell scripts (shellcheck), the Python ones (ruff) and clang-tidy over the sources
# that need no SDL; tools/static-analysis.sh has it for the rest. A missing
# tool fails the target. Off: variables declared at the top of a function,
# functions that only a test calls too, and the types of PeerTalk's callbacks. A finding is mended, or excused where it stands.
file(GLOB BT_SCRIPTS RELATIVE ${PROJECT_SOURCE_DIR} CONFIGURE_DEPENDS
     build-all.sh tools/*.sh tools/art/*.sh tools/art/*/*.sh tests/*.sh server/*.sh)
# One file a run: clang-tidy 18 invents a va_list finding in the second.
set(tidy)
foreach(file ${RULES} anim.c nearmiss.c poses.c blit1.c blit8.c frameplan.c sndres.c)
    list(APPEND tidy COMMAND clang-tidy --quiet src/${file} -- -std=c89
         -DBT_HOST_TEST -Itests -Iinclude)
endforeach()
add_custom_target(health
    COMMAND lizard -C 15 -a 7 -T nloc=80 -W tools/lizard-whitelist.txt
            --warnings_only src include server
    COMMAND cppcheck --quiet --error-exitcode=1 --inline-suppr --enable=unusedFunction
            --check-level=exhaustive --suppress=staticFunction
            -DBT_PROFILE -DBT_AUTOPLAY_TEXT=1 -D__m68k__=1 -Iinclude src
    COMMAND cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c89
            --enable=warning,style,performance,portability
            --check-level=exhaustive --suppress=missingIncludeSystem
            --suppress=variableScope --suppress=constParameterCallback
            --suppress=staticFunction -Iinclude src
    COMMAND jscpd --min-lines 10 --ignore-identifiers --reporters console
            --threshold 0 src server
    COMMAND cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99
            --enable=warning,style,performance,portability
            --check-level=exhaustive --suppress=missingIncludeSystem
            --suppress=missingInclude --suppress=variableScope
            --suppress=staticFunction --suppress=constParameterCallback
            "-DPTS_USAGE=\"\"" "-DPTS_OPTIONS=\"\"" -Iinclude server
    COMMAND ruff check --no-cache tools tests
    COMMAND shellcheck ${BT_SCRIPTS}
    ${tidy}
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    VERBATIM)

# Mutation testing: tools/mutants.cmake. MIN is the least share caught.
add_custom_target(mutants
    COMMAND ${CMAKE_COMMAND} -DBIN=${CMAKE_BINARY_DIR}/mutants -DMIN=80
            -P tools/mutants.cmake
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    USES_TERMINAL)
