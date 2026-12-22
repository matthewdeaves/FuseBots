/*
 * movement.c -- Resolution-independent movement accumulator. See movement.h.
 *
 * Extracted from player.c (011-macosx-sdl2) so the accumulator arithmetic is
 * host unit testable, isolated from the Player/Toolbox state around it.
 */
#include "movement.h"

short Move_AccumStep(short accum, short tileSize, short deltaTicks,
                     short ticksPerTile, short *outAccum)
{
    short a;

    if (ticksPerTile <= 0) {   /* defensive: never true for valid stats */
        *outAccum = accum;
        return 0;
    }

    a = (short)(accum + tileSize * deltaTicks);
    if (a >= 0) {       /* one hardware divide on a 68000 */
        *outAccum = (short)((unsigned short)a % (unsigned short)ticksPerTile);
        return (short)((unsigned short)a / (unsigned short)ticksPerTile);
    }
    *outAccum = (short)(a % ticksPerTile);
    return (short)(a / ticksPerTile);
}
