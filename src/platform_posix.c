/*
 * platform_posix.c -- POSIX/SDL2 time base (011-macosx-sdl2).
 *
 * The shared game core times everything in "ticks" (Mac TickCount units,
 * 1/60.15 sec on real hardware). On SDL we derive the same 60 Hz tick from
 * the SDL millisecond clock so all the tick-based gameplay and network timers
 * behave identically to the classic builds. SDL_GetTicks (SDL 2.0.3 has no
 * 64-bit clock) begins anew after 49.7 days, so what has passed since the last
 * call is added up here.
 */
#include "sdl_backend.h"

long TickCount(void)
{
    static unsigned long long sum;
    static Uint32 was;
    Uint32 now = SDL_GetTicks();

    sum += (Uint32)(now - was);
    was = now;
    return (long)(sum * 60ULL / 1000ULL);
}
