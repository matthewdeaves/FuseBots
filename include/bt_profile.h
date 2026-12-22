/*
 * bt_profile.h -- Per-phase frame timing for the classic and Carbon builds.
 * Configure with -DBOMBERTALK_PROFILE=ON; averages go to the log as warnings
 * every 128 frames. Compiles to nothing otherwise. Code is in main.c.
 */
#ifndef BT_PROFILE_H
#define BT_PROFILE_H

#define PROF_NET      0   /* Net_Poll, Input_Poll, Sound_Idle */
#define PROF_UPDATE   1
#define PROF_RESTORE  2   /* background to work buffer */
#define PROF_SPRITES  3
#define PROF_HUD      4
#define PROF_PRESENT  5   /* work buffer to window */
#define PROF_DRAW     6   /* all of Screens_Draw */
#define PROF_PHASES   7

#ifdef BT_PROFILE
void Prof_Begin(short phase);
void Prof_End(short phase);
#define PROF_BEGIN(p) Prof_Begin(p)
#define PROF_END(p)   Prof_End(p)
#else
#define PROF_BEGIN(p) ((void)0)
#define PROF_END(p)   ((void)0)
#endif

#endif /* BT_PROFILE_H */
