/*
 * layout.h -- Where everything on the menus stands.  The numbers are in
 * uiplaces.def, the art's contract, for the Mac SE's window and the colour
 * one (the SDL window is the colour one doubled); this gives them names and
 * puts together those that count from another.  The screens draw from these
 * and the mouse is read against them, so what is seen and what can be clicked
 * cannot drift apart.
 */
#ifndef LAYOUT_H
#define LAYOUT_H

#include "renderer.h"

enum { LAY_SE, LAY_COLOUR, LAY_SIZES };
#define LAY_SE_W     512
#define LAY_SE_H     312
#define LAY_COLOUR_W 640
#define LAY_COLOUR_H 416

enum {
#define UI_BOX(n, a, b, c, d, e, f, g, h)          UI_##n,
#define UI_TEXT(n, al, sz, a, b, c, d, e, f)       UI_##n,
#define UI_SHEET(n, f, c, r, sw, sh, sc, how, cw, ch, cc, gr)
#include "uiplaces.def"
#undef UI_BOX
#undef UI_TEXT
#undef UI_SHEET
    UI_PLACES
};

/* The lobby's choices, in the order up and down go through them: the left
 * column, the middle, the right. */
enum { ROW_ROBOT, ROW_PLAYERS, ROW_VOLUME, ROW_MAP, ROW_READY, ROW_BOTS,
       ROW_LEVEL, ROW_BESTOF, ROWS };

/* The size of words set in the sheet of heading letters (ui.h). */
#define LAY_HEAD 4

/* A sheet of uiplaces.def at one size: a cell, its frame's corner (0: a
 * picture), and how many cells each way. */
typedef struct {
    short cw, ch, corner, cols, rows;
} LaySheet;

/* A place, and for words their side and size (UI_LEFT.., UI_SMALL.. or
 * LAY_HEAD). */
typedef struct {
    short x, y, w, h;       /* words: w is their room, h 0 */
    short align, size;
} LayPlace;

/* All of these are in the window's pixels for `size`; a screen doubles them
 * on SDL (Screens_Scale). */
void Layout_Get(short size, short id, LayPlace *out);
/* The same moved by dx, dy. */
void Layout_At(short size, short id, short dx, short dy, LayPlace *out);
/* What a lobby choice is clicked on and drawn as: its drawer, or Ready. */
void Layout_Row(short size, short row, LayPlace *out);
void Layout_Sheet(short size, short sheet, LaySheet *out);   /* UIS_* */
/* The middle of the i-th of n players standing a step apart, centred. */
short Layout_Column(short size, short i, short n);

#endif /* LAYOUT_H */
