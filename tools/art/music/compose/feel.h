/* feel.h -- What listeners would probably hear in a piece: the few things that do
 * most for a feeling, read from its score (EMOTION.md, 1). */
#ifndef FEEL_H
#define FEEL_H
#include "measure.h"
#include "score.h"

enum { HAPPY, SAD, PEACEFUL, SCARY, FEELINGS };

typedef struct {
    double pace;                    /* moments a second when a note begins */
    double major;                   /* share of the time; -1: no plan */
    double top;                     /* the highest voice, MIDI, on average */
    double length;                  /* its notes, seconds */
    double loud;                    /* dB(A) */
    double bright;                  /* the middle of its harmonics, in Hz */
    double dense;                   /* voices at once */
    double hears[FEELINGS];         /* what they add up to, -1 to 1 or so */
} Feel;

void Feel_Of(Feel *f, const Score *s, const Band *b, double loud);
/* The table, one line; and whether what is meant is what comes out. */
void Feel_Say(const Feel *f, const Score *s);

#endif
