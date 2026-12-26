/*
 * keys.h -- Which key does what for the two players at this computer, by the
 * Mac's key codes (app.h), and what the keys are called.
 */
#ifndef KEYS_H
#define KEYS_H

#include <stddef.h>

enum { ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT, ACT_BOMB, ACTS };

#define KEYS_LEN (2 * ACTS)     /* the first player's, then the second's */

/* The usual ones: up, down, left, right, and the bomb. */
#define USUAL_WALK1 KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW, KEY_RIGHT_ARROW
#define USUAL_BOMB1 KEY_SPACE
#define USUAL_WALK2 KEY_W, KEY_S, KEY_A, KEY_D
#define USUAL_BOMB2 KEY_TAB
#define KEYS_USUAL  USUAL_WALK1, USUAL_BOMB1, USUAL_WALK2, USUAL_BOMB2

/* As chosen; gKeysOwn: other than at first, so that the usual ones can be
 * asked for the quick way. */
extern unsigned char gKeys[KEYS_LEN];
extern int gKeysOwn;

void Keys_Usual(void);
/* Takes all of them, or 0 and none if one may not be, or does two things. */
int  Keys_Take(const unsigned char *keys);
/* May this key walk or lay a bomb?  Not those the game has a use for. */
int  Keys_Free(int code);
const char *Keys_Name(int code);        /* "?" for one we have no name for */
/* "Arrows", or the four walking keys of player 0 or 1. */
#define KEYS_WALK_MAX 40
void Keys_Walk(int player, char *out, size_t size);

#endif /* KEYS_H */
