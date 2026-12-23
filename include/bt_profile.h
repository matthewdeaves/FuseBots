/*
 * bt_profile.h -- Per-phase frame timing (notes/performance.md). Build with
 * -DFUSEBOTS_PROFILE=ON, or PROFILE=1 for the SDL scripts. Such a build plays
 * one fixed four-player round by itself, logs the figures as warnings and
 * quits. Compiles to nothing otherwise. Code is in profile.c, or in bench.c on
 * the classic Macs (report on screen and in a file); each platform supplies
 * only Prof_Clock.
 */
#ifndef BT_PROFILE_H
#define BT_PROFILE_H

#define BENCH_SEED   12345UL   /* the classic build's session seed */

#define PROF_NET      0   /* Net_Poll */
#define PROF_INPUT    1   /* Input_Poll, Sound_Idle */
#define PROF_UPDATE   2   /* all of Screens_Update, the bots included */
#define PROF_BOTS     3   /* inside update */
#define PROF_DRAW     4   /* all of Screens_Draw, the rest inside it */
#define PROF_PRESENT  5   /* work buffer to window */
#define PROF_RESTORE  6   /* background to work buffer (classic) */
#define PROF_SPRITES  7   /* (classic) */
#define PROF_HUD      8   /* (classic) */
#define PROF_EVENTS   9   /* WaitNextEvent and what it brings (classic) */
#define PROF_PHASES   10

#ifdef BT_PROFILE
void Prof_Begin(short phase);
void Prof_End(short phase);
void Prof_Scene(void);                /* before each update: drive the round */
long Prof_Ticks(long ticks);          /* the scene's own steady clock */
void Prof_Frame(void);                /* after each frame is drawn */
unsigned long Prof_Clock(void);       /* platform: microseconds, may wrap */
#define PROF_BEGIN(p) Prof_Begin(p)
#define PROF_END(p)   Prof_End(p)
#define PROF_SCENE()  Prof_Scene()
#define PROF_TICKS(t) Prof_Ticks(t)
#define PROF_FRAME()  Prof_Frame()
#else
#define PROF_BEGIN(p) ((void)0)
#define PROF_END(p)   ((void)0)
#define PROF_SCENE()  ((void)0)
#define PROF_TICKS(t) (t)
#define PROF_FRAME()  ((void)0)
#endif

/* With FUSEBOTS_AUTOPLAY as well, the build times one real network match
 * instead (matchstat.c). */
#if defined(BT_PROFILE) && defined(BT_AUTOPLAY_TEXT)
#define BT_MATCH_STATS
void Prof_Message(short out, unsigned char type, long len);
void Prof_Finish(void);               /* the report, once the log is closed */
#define PROF_MESSAGE(o, t, n) Prof_Message(o, t, n)
#define PROF_FINISH()         Prof_Finish()
#else
#define PROF_MESSAGE(o, t, n) ((void)0)
#define PROF_FINISH()         ((void)0)
#endif

/* The timed match on a 68000 also shows where it is stuck, if it ever is
 * (stall.c). */
#if defined(BT_MATCH_STATS) && defined(__m68k__)
#define BT_STALL
void Stall_Start(void);
void Stall_Stop(void);                /* before the program goes away */
void Stall_Beat(void);                /* a frame has been drawn */
void Stall_Phase(short phase);
#define STALL_START()  Stall_Start()
#define STALL_STOP()   Stall_Stop()
#define STALL_BEAT()   Stall_Beat()
#define STALL_PHASE(p) Stall_Phase(p)
#else
#define STALL_START()  ((void)0)
#define STALL_STOP()   ((void)0)
#define STALL_BEAT()   ((void)0)
#define STALL_PHASE(p) ((void)0)
#endif

#endif /* BT_PROFILE_H */
