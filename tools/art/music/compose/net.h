/*
 * net.h -- The Tonnetz: every triad is a triangle of three notes, and shares an
 * edge, two notes, with three others. A walk from triangle to triangle is the
 * plan of a section; HARMONY.md says what for.
 *
 *   P  major and minor on the same root          one voice, a semitone
 *   L  C and E minor                             one voice, a semitone
 *   R  C and A minor                             one voice, a whole tone
 *   N  C and F minor, S  C and C# minor          one common tone
 *   H  C and A flat minor: the far side, no common tone, all by a semitone
 * Others are spelled as steps taken at once, such as RL.
 */
#ifndef NET_H
#define NET_H

typedef struct {
    int root, minor;            /* 0 is C */
    unsigned more;              /* further notes that belong, one bit each */
    int at, steps;
    char move[8];               /* how it was reached; "" for a beginning */
    int voice[3];               /* MIDI; each goes the shortest way */
} Triad;

unsigned Triad_Notes(const Triad *t);               /* the three, as bits */
void Triad_Name(const Triad *t, char *out);         /* at least 8 bytes */
/* The triad that `move` leads to; 0 if it is no move. */
int Triad_Move(const Triad *from, const char *move, Triad *to);
int Triad_Common(const Triad *a, const Triad *b);
/* Takes the voices of `from` to the tones of `to` with the least movement, and
 * says how many semitones that is together. */
int Triad_Lead(const Triad *from, Triad *to);
/* A tone of b that a does not have: the one nearest to b's root upwards. */
int Triad_New(const Triad *a, const Triad *b);

#endif
