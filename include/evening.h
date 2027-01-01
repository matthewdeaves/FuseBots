/*
 * evening.h -- What is remembered beyond a match: how many each robot has won
 * this evening, on this computer.  An evening ends with eight hours without.
 */
#ifndef EVENING_H
#define EVENING_H

#include <stddef.h>
#include "coredefs.h"

#define EVENING_HOURS 8

void Evening_Set(const unsigned char *won, unsigned long hour);
void Evening_Get(unsigned char *won, unsigned long *hour);
/* The match's winners, a bit for each robot's colour; none for a draw. */
void Evening_Won(int colours, unsigned long now);
/* "Tonight: Pip 3, Rusty 1", by day "Today: ...", or empty while there is one
 * match to tell of. */
#define EVENING_MAX 64
void Evening_Say(char *out, long size);

/* The match's winners: a bit for each slot, 0 if it is drawn. */
int  Match_Winners(void);
/* How it was won. */
enum { WON_PLAIN, WON_CLEAN, WON_CLOSE };
int  Match_How(void);

#endif /* EVENING_H */
