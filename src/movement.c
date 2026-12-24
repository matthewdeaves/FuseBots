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
