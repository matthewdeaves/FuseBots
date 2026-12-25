/*
 * tips.h -- The one line a player at this computer is told in play, over the
 * field: what a power-up does the first time one is picked up, and which key
 * lays a bomb while none has been laid.
 */
#ifndef TIPS_H
#define TIPS_H

#define TIP_TICKS  150          /* how long a power-up's line stands */
#define TIP_IDLE   480          /* and how long before the key's comes */

/* Once a frame: the line to show now, or NULL.  Known by its address. */
const char *Tips_Step(short ticks);
void Tips_Forget(void);         /* as at the program's start, for the tests */

#endif /* TIPS_H */
