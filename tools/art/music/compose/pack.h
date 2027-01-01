/* pack.h -- Instruments and scores as the bytes the old Macs' player reads
 * (player/tune.c describes them). */
#ifndef PACK_H
#define PACK_H
#include "score.h"

typedef struct {
    unsigned char *data;
    long size;
} Bytes;

typedef struct {
    Bytes bytes;
    int slot[MOST_INSTRUMENTS];             /* where the bank has it; -1: not */
    int drum[MOST_DRUMS][3];                /* as loud as it is, soft, a ghost */
    int wide;                               /* samples a tick / 185 */
    int waves;
} Bank;

/* What the scores need, of those with the same `se`. */
void Pack_Bank(Bank *k, const Band *b, const Score *s, int scores, int se, int wide);
void Pack_Tune(Bytes *t, const Bank *k, const Score *s);
#endif
