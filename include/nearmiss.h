/*
 * nearmiss.h -- Who has just got away from a blast?  For show only, like
 * anim.h: it reads the game state and keeps its own few places.
 */
#ifndef NEARMISS_H
#define NEARMISS_H

#include "core.h"

#define NEAR_AGO    15      /* ticks: a quarter of a second */
#define NEAR_REST   60      /* ticks: not more than one a second */

/* A round begins: nobody has been anywhere. */
void Near_Reset(void);

/*
 * Once a frame of play.  Returns the slot that was on a tile now in flames
 * within the last NEAR_AGO ticks and stands next to it, clear of the fire,
 * or -1.  A player at this computer is named before anybody else.
 */
int Near_Tick(const Core *c, short dt);

#endif /* NEARMISS_H */
