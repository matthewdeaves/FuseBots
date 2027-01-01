/*
 * movement.c -- Resolution-independent movement accumulator. See movement.h.
 *
 * On its own, with no state and no Toolbox, so the arithmetic is host unit
 * testable.
 */
#include "movement.h"

short Move_AccumStep(short accum, short tileSize, short deltaTicks,
                     short ticksPerTile, short *outAccum)
{
    unsigned short a;

    if (ticksPerTile <= 0) {   /* defensive: never true for valid stats */
        *outAccum = accum;
        return 0;
    }

    /* one hardware divide on a 68000 */
    a = (unsigned short)(accum + tileSize * deltaTicks);
    *outAccum = (short)(a % (unsigned short)ticksPerTile);
    return (short)(a / (unsigned short)ticksPerTile);
}
