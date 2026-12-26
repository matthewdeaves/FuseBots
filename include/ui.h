/*
 * ui.h -- The menus' pieces and words, put where layout.h says: in window
 * pixels, doubled on SDL.  dx and dy move a place, in the table's own pixels.
 */
#ifndef UI_H
#define UI_H

#include "layout.h"

#define UI_WORDS_MAX 80

/* A key to press and what it does; `hit` is what a click there is, or
 * HIT_NONE. */
typedef struct {
    const char *cap, *words;
    short hit;
} UiKey;

short Ui_Size(void);                    /* LAY_SE or LAY_COLOUR */
short Ui_Scaled(short v);
void Ui_Place(short id, short dx, short dy, LayPlace *p);

/* ---- the pieces (uiplaces.def's sheets, UIS_*), in window pixels ---- */
/* One cell of a sheet with its top left at (x, y); ink: Renderer_UiPart. */
int  Ui_Cell(short sheet, short col, short row, short x, short y, short ink);
/* The same at a place of the table. */
void Ui_Piece(short id, short dx, short dy, short sheet, short col,
              short row, short ink);
/* A frame's cell stretched over w x h: its corners as they are, its edges and
 * middle repeated.  A plain box stands in when there is no sheet. */
void Ui_Frame(short sheet, short row, short x, short y, short w, short h);
void Ui_Box(short id, short dx, short dy, short sheet, short row);
/* A button (UI_BTN_*), and a click there is `hit`. */
void Ui_Button(short hit, short id, short dx, short dy, short state);
/* The colour of words on a button or a drawer in this state. */
short Ui_Ink(short state);
/* The mark that stands at the left end of what is chosen, at its place in
 * window pixels. */
/* The spark at the left of what is chosen, one of two pictures; where it is. */
short Ui_SparkBeat(void);
void Ui_SparkRect(const LayPlace *chosen, UiRect *out);
void Ui_Spark(const LayPlace *chosen);
void Ui_Hang(short id, short sheet);
/* A triangle of n columns, its left end at x and its middle line at y, in
 * window pixels, pointing left or right. */
void Ui_Arrow(short x, short y, short n, int left, short ink);
/* One at each end of a place: here is a choice, that way it goes. */
#define UI_ARROW 4
void Ui_Arrows(short id, short dx, short dy, short ink);
/* How wide a heading is in the sheet of letters, and it written, its middle
 * at x.  Capitals, figures and !():'-., only. */
short Ui_HeadWidth(const char *text);
void Ui_Head(short x, short y, const char *text);
/* Words at a place of the table.  They must fit: what does not is cut, and
 * the tests count it (GkText_Cut()).  Somebody's name may be cut. */
void Ui_Words(short id, short dx, short dy, const char *text, short colour);
void Ui_Name(short id, short dx, short dy, const char *name, short colour);
/* A key cap with its word, at a place of the table. */
void Ui_Cap(short id, const char *word);
/* A row of keys with what they do, centred at the place. */
void Ui_Keys(short id, const UiKey *keys, short n);

/* Sentences so far that were wider than their place: the tests ask for 0. */
extern short gUiTooWide;

#endif /* UI_H */
