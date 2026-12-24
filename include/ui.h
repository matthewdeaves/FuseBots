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
void Ui_Box(short id, short dx, short dy, short kind, short state);
/* The same, and a click there is `hit`. */
void Ui_Button(short hit, short id, short dx, short dy, short state);
/* Words at a place of the table, cut from the end to its room. */
void Ui_Words(short id, short dx, short dy, const char *text, short colour);
/* A key cap with its word, at a place of the table. */
void Ui_Cap(short id, const char *word);
/* A row of keys with what they do, centred at the place. */
void Ui_Keys(short id, const UiKey *keys, short n);

#endif /* UI_H */
