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

void Tally_New(void);               /* a match begins */
void Tally_Close(int winner);       /* the referee: the round is over */
void Tally_Put(unsigned char *m);   /* TALLY_LEN bytes */
void Tally_Get(const unsigned char *m);

#endif /* TALLY_H */
