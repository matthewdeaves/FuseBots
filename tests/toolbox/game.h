/* Stands in for include/game.h where a test compiles a classic file as it is:
 * the few Toolbox names it uses, which the test then supplies. */
#ifndef TOOLBOX_GAME_H
#define TOOLBOX_GAME_H

#include "coredefs.h"
#include "app.h"

typedef unsigned int KeyMap[4];     /* 128 bits */

void GetKeys(KeyMap keys);
long TickCount(void);

#endif
