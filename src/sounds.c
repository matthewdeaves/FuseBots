/*
 * sounds.c -- See sound.h. What both backends share: the list of the sounds,
 * and which take of one comes next.
 */
#include "sound.h"

const SoundKind kSounds[SND_COUNT] = {
#define SOUND(id, name, takes, few, rank) { name, takes, few, rank },
#include "sounds.def"
#undef SOUND
};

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
