/*
 * tally.h -- what a round and the match have counted, for the cards.
 *
 * The referee closes a round's counts into the match's and its END carries
 * both, so every machine shows the same figures and the same reason.
 */
#ifndef TALLY_H
#define TALLY_H

/* bytes in END: knocks, crates, match knocks, match crates (16 bits), why
 * with the rival's slot in its high half, the rival's figure, by, chain */
#define TALLY_LEN (MAX_PLAYERS * 7 + 2)

/* What the last card says of a player beyond the figures. */
enum { AWARD_NONE, AWARD_BLASTER, AWARD_CRATES, AWARD_GENTLE };

/* The AWARD_* of slot i over the match: one alone in knocking most out, one
 * alone in breaking most crates, one alone in knocking out nobody. */
int Tally_Award(int i);
void Tally_New(void);               /* a match begins */
void Tally_Close(int winner);       /* the referee: the round is over */
void Tally_Put(unsigned char *m);   /* TALLY_LEN bytes */
void Tally_Get(const unsigned char *m);

/* What a slot holds of the power-ups, in PW_* order from PW_FLAME. */
#define POWERS (PW_COUNT - 1)
void Tally_Holds(int slot, unsigned char *v);

#endif /* TALLY_H */
