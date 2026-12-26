/*
 * sound.h -- Fire-and-forget sound. Never blocks, never required: every call
 * is safe when sound is missing, off, or failed to start.
 */
#ifndef SOUND_H
#define SOUND_H

/* The sounds, in sounds.def's order; SND_COUNT says how many. */
enum {
#define SOUND(id, name, takes, few, rank) id,
#include "sounds.def"
#undef SOUND
    SND_COUNT
};
/* All their takes together: each is a file. */
enum { SND_FILES = 0
/* NOLINTNEXTLINE(bugprone-macro-parentheses) ; the plus is the point */
#define SOUND(id, name, takes, few, rank) + takes
#include "sounds.def"
#undef SOUND
};

typedef struct {
    const char *name;
    unsigned char takes, few;       /* few: on a Mac with one voice */
    unsigned char rank;
} SoundKind;

extern const SoundKind kSounds[SND_COUNT];

/* Which of `takes` takes comes next, from 0: never the last one again. */
short Sound_NextTake(short id, short takes);

#define MUS_NONE        0
#define MUS_TITLE       1
#define MUS_GAME        2
#define MUS_SUDDEN      3   /* from sudden death to the round's end */
#define MUS_MATCH       4   /* a match is won: played once */

#define SND_VOLUME_MAX     10   /* steps of 10%, on top of the Mac's own */
/* A test build plays itself, often at night: silent, but every sound is still
 * mixed and started, so its timings stay true. - and + work as usual. */
#if defined(BT_PROFILE) || defined(BT_AUTOPLAY_TEXT)
#define SND_VOLUME_DEFAULT 0
#else
#define SND_VOLUME_DEFAULT 5
#endif

void Sound_Init(void);
void Sound_Shutdown(void);
void Sound_Idle(void);              /* once per main loop pass */
void Sound_Post(short id);          /* a take of it; one that ranks as high may interrupt */
void Sound_Music(short track);      /* no-op where music is not supported */
void Sound_SetEnabled(int on);
int  Sound_IsEnabled(void);
/* Quiet while the game is in the background; what the player chose stays. */
void Sound_Suspend(int away);
short Sound_OfEvent(short ev);     /* the SND_* of an EV_*; -1: none such */
void Sound_SetVolume(short level);  /* 0..SND_VOLUME_MAX, clamped */
short Sound_Volume(void);

#endif /* SOUND_H */
