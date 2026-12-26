/*
 * input_order.h -- which of the direction keys held counts: the newest.
 * For the two input back ends only.
 */

#ifndef INPUT_ORDER_H
#define INPUT_ORDER_H

#include "input.h"

#define HELD_UP     1
#define HELD_DOWN   2
#define HELD_LEFT   4
#define HELD_RIGHT  8

typedef struct {
    unsigned char was, top;
} KeyOrder;

/* held is a mask of the above; returns the one bit that counts, or 0.  Keys
 * first seen together, or left over once the newest is let go, go in the
 * order of the bits. */
static int NewestDir(KeyOrder *o, int held)
{
    int fresh;

    /* none or one, as nearly every frame: nothing to order */
    if (!(held & (held - 1))) return o->top = o->was = (unsigned char)held;
    fresh = held & ~o->was;
    o->was = (unsigned char)held;
    if (fresh) o->top = (unsigned char)(fresh & -fresh);
    else if (!(o->top & held)) o->top = (unsigned char)(held & -held);
    return o->top;
}

/* The direction those keys ask for, unless something else gave one before */
static void ReadDirs(InputIntent *out, int held, KeyOrder *order)
{
    int dir = NewestDir(order, held);

    if (out->dx != 0 || out->dy != 0) return;
    if (dir == HELD_UP) out->dy = -1;
    else if (dir == HELD_DOWN) out->dy = 1;
    else if (dir == HELD_LEFT) out->dx = -1;
    else if (dir == HELD_RIGHT) out->dx = 1;
}

#endif
