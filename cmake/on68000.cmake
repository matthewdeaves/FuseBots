# In the 68000 build: the routines written for it against their C, on GameKit's
# simulated 68000, and what they cost.    ctest --output-on-failure
include(${gamekit_SOURCE_DIR}/cmake/sim68k.cmake)

# Compiled as they are for the game, the rules with -O3 where that has it: a
# file's options count in its own folder only, so they are here.
bt_sources(BT_RULES LAYER rules BUILDS both)
add_library(on68000 STATIC src/blit1.c src/frameplan.c src/sndres.c
    ${BT_RULES} tests/twins_c.c)
target_include_directories(on68000 PUBLIC include)
gk_simulated_test(twins FROM tests/test_twins.c ON on68000)
gk_simulated(cycles FROM tests/cycles.c ON on68000 gk_core)
