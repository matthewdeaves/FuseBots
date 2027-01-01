/*
 * anim.h -- Which picture now? (notes/animation.md)
 *
 * Reads the game state once a frame and answers for the screens: player
 * poses, bomb, flame, block and power-up frames, a small pool of effects,
 * the HUD and score card bounces, the start count, the shake and the iris.
 * No drawing, no Toolbox, no malloc. The rules never read any of it and none
 * of it is sent: without it the game plays the same.
 *
 * Positions and offsets are in units, UNIT (256) per tile, like core.h; a
 * screen multiplies by gGame.tileSize / UNIT. Times are ticks (1/60 s).
 *
 * Use: Anim_Init() once; every frame Anim_Tick() first, then ask.
 */
#ifndef ANIM_H
#define ANIM_H

#include "core.h"
#include "artdefs.h"

/* What the machine can afford. */
enum { ANIM_TIER_SE = 0, ANIM_TIER_COLOUR, ANIM_TIER_FULL };

#ifdef __m68k__
#define ANIM_FX_MAX     16
#else
#define ANIM_FX_MAX     48      /* the full tier's effects; less below */
#endif
#define ANIM_SEATS      MAX_PLAYERS

void Anim_Init(int tier);
int  Anim_Full(void);    /* a fast machine: everything moves */

/* Once a frame, in every screen. c may be NULL outside the game. */
void Anim_Tick(const Core *c, short dt);

/* ---- The field ---- */

/* ART_POSE_* for a slot, or -1 when it is not drawn. */
int Anim_PlayerPose(const Core *c, int slot);
/* 0 .. ART_BOMB_FRAMES - 1 */
int Anim_BombFrame(const CBomb *b);
/* of one that another's fire will set off before its own time */
int Anim_BombDue(const CBomb *b);
/* ART_MARK_* look of a bomb: how far it reaches, and whether it pierces. */
int Anim_BombLook(const CBomb *b);
/* For 1 to FLAME_TICKS ticks of flame left on a tile: 0 .. ART_FLAME_FRAMES
 * - 1. With none left it cannot kill, and no flame is drawn. */
const unsigned char *Anim_FlameFrames(void);
/* 0 .. ART_CRUMBLE_FRAMES - 1, or -1 */
int Anim_CrumbleFrame(const Core *c, int col, int row);
/* 0 .. ART_POWER_FRAMES - 1; neighbours are out of step */
int Anim_PowerFrame(int col, int row);
/* What stirs on the field's border now: flowers, valves, crystals, on the
 * tiles that are ART_TILE_BORDER_B. frame: 0 .. ART_LIFE_FRAMES - 1. Never
 * two at a time on the Mac SE. Returns how many. */
#define LIFE_PLACES 5
typedef struct { unsigned char c, r, frame; } LifeCell;
int Anim_Life(short theme, LifeCell *out);

/* A pickup a blast destroyed: the item flashes in the flames and falls apart.
 * Not a picture of its own, so it follows the ART_FX_* kinds. */
#define ANIM_FX_BURN    ART_FX_KINDS

typedef struct {
    short x, y;                 /* top left of the effect's tile, units */
    short kind, frame;          /* ART_FX_* or ANIM_FX_BURN, and
                                 * 0 .. ART_FX_FRAMES - 1 */
    short item;                 /* ANIM_FX_BURN: ART_POWER_* */
} AnimFx;

/* Fills *out and returns 1 when entry i (0 .. ANIM_FX_MAX - 1) is showing. */
int Anim_Effect(int i, AnimFx *out);
/* How many entries this machine uses: none from there on ever shows. */
int Anim_EffectSlots(void);

/* Offset of the field, units; (0, 0) at rest and always on the SE. */
void Anim_Shake(short *dx, short *dy);

/* How high the HUD draws a slot's number: stat 0 bombs, 1 range, 2 speed. */
int Anim_HudLift(int slot, int stat);
/* Whether any of a slot's counts or its mark is moving: nearly never. */
int Anim_HudMoves(int slot);
/* UNIT fractions the shield mark swells by, just after it is won or lost */
int Anim_HudPop(int slot);

/* The start count. Anim_Count is told Session_Countdown() once a frame
 * (3, 2, 1 while counting, 0 otherwise). Anim_Banner returns ANIM_BANNER_* (ANIM_BANNER_ONE
 * + count - 1 for a number) and how far above its resting place to draw it.
 * It never holds anything up. */
#define ANIM_COUNT_MAX  3
enum { ANIM_BANNER_NONE = 0, ANIM_BANNER_READY, ANIM_BANNER_GO,
       ANIM_BANNER_ONE, ANIM_BANNER_TWO, ANIM_BANNER_THREE };
void Anim_Count(int count);
int Anim_Banner(short *lift);

/* ---- A blast only just missed (nearmiss.h) ---- */

/* 1 once, on the frame somebody got away. */
int Anim_NearMiss(void);
/* How high a slot's player hops for it, units: 0 as nearly always. */
int Anim_Hop(int slot);
/* 1 while the puff of it shows, with the top left of its tile, units. */
int Anim_Puff(short *x, short *y);

/* ---- Shields ---- */

/* The ART_SHIELD_* frame to draw over a slot's player, or -1: the bubble
 * loops while the shield is held, then shatters once. */
int Anim_ShieldFrame(const Core *c, int slot);
/* 1 on the frames a player, safe after a break, is left undrawn. */
int Anim_Blink(const Core *c, int slot);

/* ---- Transitions ---- */

enum { ANIM_IRIS_NONE = 0, ANIM_IRIS_AT, ANIM_IRIS_CENTRE };

/* The iris for this frame: ANIM_IRIS_AT fills *x, *y with a point on the
 * field (units), ANIM_IRIS_CENTRE means the middle of the window. *step is
 * for Renderer_DrawIris. It opens on the local player at a round start,
 * closes on the winner before the score card, opens on the card, and opens
 * after Anim_OpenScreen(). Input is never held. */
int  Anim_Iris(short *x, short *y, short *step);
void Anim_OpenScreen(void);

/* ---- Score and match cards ---- */

int Anim_DancePose(void);               /* the winner, on the card */
int Anim_TrophyLift(void);              /* the trophy drops in and settles */
/* The score to print: the winner's counts up a moment after the card
 * appears, and *lift bounces when it does. */
int Anim_Score(const Core *c, int slot, short *lift);

/* Confetti over a winner's card. Piece i (0 on) is at (*x, *y), each in
 * thousandths of the window, *width quarters (1..4) of its full width as it
 * tumbles; FALSE past the last one the machine can
 * afford. Anim_ConfettiStep changes when any piece has moved. */
int Anim_Confetti(int i, short *x, short *y, short *width);
int Anim_ConfettiStep(void);

/* A player who did not win, on the card: slumped, sighing and, if there is a
 * winner to applaud (clap), clapping, each seat in its own time. Returns
 * ART_CARD_LOSE + 0..3. */
int Anim_LoserPose(int seat, int clap);

/* ---- Menu and lobby ---- */

/* A character standing in seat 0 .. ANIM_SEATS - 1: idles and blinks out of
 * step with the others, hops in when present turns on, cheers when ready.
 * Call every frame for every seat. Returns ART_POSE_*, or -1 if absent. */
int Anim_SeatPose(int seat, int present, int ready, short *lift);

/* ---- Easing, integer only. t runs 0 .. dur, the result 0 .. range. ---- */

int Anim_EaseIn(int t, int dur, int range);
/* 0 -> height -> 0 */
int Anim_Arc(int t, int dur, int height);
/* Height left while something falls from `height`, lands and bounces twice:
 * height at 0, 0 from dur on. */
int Anim_Settle(int t, int dur, int height);

#endif /* ANIM_H */
