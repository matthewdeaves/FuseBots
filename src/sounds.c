/*
 * sounds.c -- See sound.h. What both backends share: the list of the sounds,
 * and which take of one comes next.
 */
#include "core.h"
#include "sound.h"

const SoundKind kSounds[SND_COUNT] = {
#define SOUND(id, name, takes, few, rank) { name, takes, few, rank },
#include "sounds.def"
#undef SOUND
};

/* One per event, in EV_* order. */
static const short kOfEvent[] = { SND_PLACE, SND_EXPLODE, SND_DEATH,
    SND_PICKUP, SND_ROUND_START, SND_ROUND_WIN, SND_DRAW, SND_HURRY,
    SND_COUNTDOWN, SND_SHIELD,
    SND_BURNT /* a burnt pickup: after the bang, the file waits */,
    SND_KICK, SND_SHOVE /* a spark's */, SND_LAND,
    SND_TAUNT_PIP /* and the robots after him: screens.c picks */,
    SND_MENU_MOVE };
/* does not compile when a new event has no sound */
typedef char SoundForEveryEvent[
    sizeof(kOfEvent) / sizeof(kOfEvent[0]) == EV_COUNT ? 1 : -1];

short Sound_OfEvent(short ev)
{
    return (short)(ev >= 0 && ev < EV_COUNT ? kOfEvent[ev] : -1);
}

short Sound_NextTake(short id, short takes)
{
    static unsigned char last[SND_COUNT];
    static unsigned short dice = 1;
    unsigned short on;

    if (id < 0 || id >= SND_COUNT || takes < 2) return 0;
    dice = (unsigned short)(dice * 25173U + 13849U);
    /* one to takes - 1 further on: so never the same */
    on = (unsigned short)((dice >> 8) % (unsigned short)(takes - 1) + 1);
    last[id] = (unsigned char)((unsigned short)(last[id] + on)
                               % (unsigned short)takes);
    return last[id];
}
