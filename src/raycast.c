/*
 * raycast.c -- Bomb explosion reach along one direction. See raycast.h.
 *
 * Extracted (behaviour-preserving) from bomb.c ExplodeBomb's per-direction
 * loop (011-macosx-sdl2) so the reach rule is host unit testable.
 */
#include "raycast.h"

/* Pointer steps, not row * columns per tile: the rules run this often
 * enough to matter on a 68000. */
short Ray_Reach(short originCol, short originRow, short dCol, short dRow,
                short range, short mapCols, short mapRows,
                const unsigned char *tiles, int *hitBlockOut)
{
    short dist, col = originCol, row = originRow;
    short step = (short)(dRow > 0 ? MAX_GRID_COLS : dRow < 0 ? -MAX_GRID_COLS : 0);
    const unsigned char *at;
    unsigned char t;

    *hitBlockOut = 0;
    if (range <= 0) return range;
    step = (short)(step + dCol);
    at = tiles + (short)(originRow * MAX_GRID_COLS) + originCol;

    for (dist = 1; dist <= range; dist++) {
        col = (short)(col + dCol);
        row = (short)(row + dRow);

        /* Off the map stops the ray short of this step. */
        if (col < 0 || col >= mapCols || row < 0 || row >= mapRows) {
            return (short)(dist - 1);
        }

        at += step;
        t = *at;

        /* A wall blocks the blast without being covered. */
        if (t == TILE_WALL) {
            return (short)(dist - 1);
        }

        /* A destructible block is covered, destroyed, and stops the ray. */
        if (t == TILE_BLOCK) {
            *hitBlockOut = 1;
            return dist;
        }

        /* Floor (or spawn/bomb): covered, ray continues. */
    }

    return range;
}
