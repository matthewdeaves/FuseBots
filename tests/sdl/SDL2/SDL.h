/* What platform_posix.c needs of SDL, its clock in the test's hand. */
#ifndef SDL_H
#define SDL_H

#include <stddef.h>

typedef unsigned int Uint32;
typedef struct { Uint32 type; } SDL_Event;

Uint32 SDL_GetTicks(void);

#endif
