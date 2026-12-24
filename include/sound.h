/*
 * sound.h -- Fire-and-forget sound. Never blocks, never required: every call
 * is safe when sound is missing, off, or failed to start.
 */
#ifndef SOUND_H
#define SOUND_H

#define SND_PLACE       0
#define SND_EXPLODE     1
#define SND_DEATH       2
#define SND_PICKUP      3
#define SND_MENU_MOVE   4
#define SND_MENU_OK     5
#define SND_ROUND_START 6
#define SND_ROUND_WIN   7
#define SND_DRAW        8
#define SND_HURRY       9
#define SND_COUNTDOWN   10      /* each number of the 3-2-1 */
#define SND_SHIELD      11      /* a shield breaking */
#define SND_KICK        12
/* other takes of the same sound, played in turn (screens.c) */
#define SND_PLACE_B     13
#define SND_PLACE_C     14
#define SND_EXPLODE_B   15      /* not loaded by a one voice Mac: its memory */
#define SND_WHISTLE     16      /* a blast only just missed */
#define SND_COUNT       17      /* how many there are */

#define MUS_NONE        0
#define MUS_TITLE       1
#define MUS_GAME        2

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
void Sound_Post(short id);          /* louder/more important ids may interrupt */
void Sound_Music(short track);      /* no-op where music is not supported */
void Sound_SetEnabled(int on);
int  Sound_IsEnabled(void);
/* Quiet while the game is in the background; what the player chose stays. */
void Sound_Suspend(int away);
void Sound_SetVolume(short level);  /* 0..SND_VOLUME_MAX, clamped */
short Sound_Volume(void);

#endif /* SOUND_H */
