/*
 * movement.h -- Resolution-independent movement accumulator.
 *
 * A walk's speed is the ticks it takes to cross one tile. Each tick adds
 * tileSize to a fractional accumulator; whole steps move out, the remainder
 * carries. The rules pass UNIT (core.h), 256 steps a tile, whatever a tile's
 * size on screen, so every machine finds the same places. Integers only;
 * tests/test_movement.c has it for other sizes too.
 */
#ifndef MOVEMENT_H
#define MOVEMENT_H

/*
 * Move_AccumStep -- Advance one axis by one frame.
 *
 *   accum         current fractional accumulator for this axis
 *   tileSize      steps per tile (UNIT)
 *   deltaTicks    elapsed ticks this frame
 *   ticksPerTile  speed: ticks to cross one whole tile
 *   outAccum      receives the carried remainder
 *
 * Returns the whole steps to move this frame. If ticksPerTile <= 0 (never
 * true for valid stats) it is a no-op rather than a divide-by-zero.
 */
short Move_AccumStep(short accum, short tileSize, short deltaTicks,
                     short ticksPerTile, short *outAccum);

#endif /* MOVEMENT_H */
