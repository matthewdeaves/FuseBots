/*
 * platform_posix.c -- POSIX/SDL2 time base (011-macosx-sdl2).
 *
 * The shared game core times everything in "ticks" (Mac TickCount units,
 * 1/60.15 sec on real hardware). On SDL we derive the same 60 Hz tick from
 * the SDL millisecond clock so all the tick-based gameplay and network timers
 * behave identically to the classic builds. SDL_GetTicks (SDL 2.0.3 has no
 * 64-bit clock) wraps after 49 days; the 64-bit scale cannot overflow before.
 */
#include "mac_shim.h"
#include <SDL2/SDL.h>

long TickCount(void)
{
    return (long)(((unsigned long long)SDL_GetTicks() * 60ULL) / 1000ULL);
}
