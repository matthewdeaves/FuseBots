/*
 * raycast.c -- How far a blast reaches in one direction. See raycast.h.
 */
#include "raycast.h"

/* A pointer and a step, nothing worked out per tile: the referee's robots
 * ask this for every bomb, and it shows on a 68000. */
short Ray_Reach(const unsigned char *at, short step, short range, int pierce)
{
    short n;

    for (n = 0; n < range; n++) {
        at += step;
        if (*at == TILE_WALL) break;        /* stops it short */
        if (*at == TILE_BLOCK && !pierce) return (short)(n + 1);
    }
    return n;
}
