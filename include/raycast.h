/*
 * raycast.h -- How far a blast reaches in one direction (portable core).
 *
 * The ray covers floor, is stopped short by a wall, and is stopped AT the
 * first crate it meets unless the bomb pierces. Pure, so the rule is host
 * tested in tests/test_raycast.c.
 */
#ifndef RAYCAST_H
#define RAYCAST_H

#include "coredefs.h"

/*
 *   at      the bomb's own tile in the map
 *   step    from a tile to the next in this direction: +-1, or +-MAX_GRID_COLS
 *   range   tiles to go at most; the caller has cut it at the map's edge
 *   pierce  crates do not stop it
 *
 * Returns how many tiles are covered: those at distance 1..n.
 */
short Ray_Reach(const unsigned char *at, short step, short range, int pierce);

#endif /* RAYCAST_H */
