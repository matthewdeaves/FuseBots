# In the 68000 build: the routines written for it against their C, on GameKit's
# simulated 68000, what they and the rules cost there, and how large the game
# is, both against tests/budget.txt.    ctest --output-on-failure
include(${gamekit_SOURCE_DIR}/cmake/sim68k.cmake)

# Compiled as they are for the game, the rules with -O3 where that has it: a
# file's options count in its own folder only, so they are here.
bt_sources(BT_RULES LAYER rules BUILDS both)
add_library(on68000 STATIC src/blit1.c src/frameplan.c src/sndres.c src/text.c
    ${BT_RULES} tests/twins_c.c)
# Text_Form is left out there: the simulator has no system for sprintf.
set_property(SOURCE src/text.c APPEND PROPERTY COMPILE_OPTIONS -ffunction-sections)
target_include_directories(on68000 PUBLIC include)
gk_simulated_test(twins FROM tests/test_twins.c ON on68000)
gk_simulated(cycles FROM tests/cycles.c ON on68000 gk_core)
add_test(NAME budget_cycles COMMAND sh -c
    "${GK_SIM} cycles.elf > cycles.txt && ${CMAKE_CURRENT_SOURCE_DIR}/tools/budget.sh cycles cycles.txt")
string(REGEX REPLACE "gcc$" "size" BT_SIZE ${CMAKE_C_COMPILER})
add_test(NAME budget_size COMMAND ${CMAKE_COMMAND} -E env SIZE=${BT_SIZE}
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/budget.sh size FuseBots.bin FuseBots.code.bin.gdb)
set_tests_properties(budget_cycles budget_size PROPERTIES TIMEOUT 900)
#   WHERE=Bot_Tick cmake --build <dir> --target rules_profile
add_custom_target(rules_profile COMMAND ${CMAKE_COMMAND} -E env PROFILE=1 ${GK_SIM} cycles.elf
    DEPENDS ${GK_SIM} cycles_elf USES_TERMINAL)
