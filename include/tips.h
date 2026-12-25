/*
 * tips.h -- What a player at this computer is told in play: over the field
 * what a power-up does, the first time one is picked up, and in the panel
 * which key lays a bomb, while none has been laid.
 */
#ifndef TIPS_H
#define TIPS_H

#define TIP_TICKS  150          /* how long a power-up's line stands */
#define TIP_IDLE   480          /* of play before the key is named */

/* Once a frame: the line to show now, or NULL.  Known by its address. */
const char *Tips_Step(short ticks);
/* Which player here is to be told his bomb key: 1 or 2, 0 for none. */
short Tips_Key(void);
void Tips_Forget(void);         /* as at the program's start, for the tests */

#endif /* TIPS_H */
