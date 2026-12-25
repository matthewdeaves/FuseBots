/*
 * frameplan.h -- What the classic renderer must restore, draw and show in one
 * frame of the field. No Toolbox, host tested (tests/test_frameplan.c).
 *
 * The screens draw every sprite every frame. The renderer collects them, and
 * only those on a tile that has to be restored are drawn again: the others
 * are still in the work buffer from the frame before.
 */
#ifndef FRAMEPLAN_H
#define FRAMEPLAN_H

#include "coredefs.h"

#define PLAN_SPRITES 448    /* two per tile, the bombs, effects and players */

typedef struct {
    short x, y;                     /* field pixels, top left */
    unsigned char w, h;
    unsigned char which, col;       /* sheet and cell: what it looks like */
    unsigned short row;
} PlanSprite;                       /* two longs and a word: see Same */

/* The tiles a sprite touches: bit c of cols for each column, and bit 15 when
 * it is in more rows than one: `more` below the first, which begins `at`
 * bytes into dirty[]. No cols when none. For Plan_Resolve's assembler. */
typedef struct {
    TileBits cols;
    unsigned char more, at;
} PlanSpan;
#define PLAN_TALL   0x8000

typedef struct {
    short cols, rows, tile;
    TileBits dirty[MAX_GRID_ROWS];  /* restore and show; bit c is column c */
    TileBits over[MAX_GRID_ROWS];   /* restore next time */
    short hudValid;                 /* the side panel is as last drawn */
    short fullPresent;              /* show the whole window */
    short count, prevCount;
    short now;                      /* which list is this frame's */
    PlanSprite *next;               /* where this frame's next sprite goes */
    short wide, high;               /* cols and rows in pixels */
    PlanSprite list[2][PLAN_SPRITES];
    PlanSpan span[2][PLAN_SPRITES];     /* of list, after Plan_Resolve */
    unsigned char draw[PLAN_SPRITES];   /* after Plan_Resolve */
} FramePlan;

/* The work buffer holds nothing of the field: restore and draw everything. */
void Plan_Reset(FramePlan *p);

/* Text or the like was drawn over these field pixels: show them now and
 * restore them next frame. */
void Plan_MarkArea(FramePlan *p, short l, short t, short r, short b);

/* The whole window, side panel included, was painted over. */
void Plan_Cover(FramePlan *p);

void Plan_Begin(FramePlan *p);
/* To add a sprite, fill in *p->next (there is always room for one), then
 * call this. It is not copied: a frame has a hundred of them. */
#define Plan_Added(p) \
    do { \
        if ((p)->count < PLAN_SPRITES - 1) { \
            (p)->next++; \
            (p)->count++; \
        } \
    } while (0)

/* Sets dirty[] (tiles to restore, then show) and draw[] (sprites of this
 * frame to draw, in the order they were added). */
void Plan_Resolve(FramePlan *p);
const PlanSprite *Plan_Sprites(const FramePlan *p);

/* The frame is on screen. */
void Plan_End(FramePlan *p);

#endif /* FRAMEPLAN_H */
