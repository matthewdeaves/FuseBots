# In the 68000 build: the routines written for it against their C, on GameKit's
# simulated 68000, and what they cost.    ctest --output-on-failure
include(${gamekit_SOURCE_DIR}/cmake/sim68k.cmake)

# compiled as they are for the game
add_library(on68000 STATIC src/blit1.c src/frameplan.c src/sndres.c
    tests/twins_c.c)
target_include_directories(on68000 PUBLIC include)
gk_simulated_test(twins FROM tests/test_twins.c ON on68000)
