/*
 * tally.c -- The counts the cards show.  See tally.h.
 */
#include <string.h>
#include "core.h"
#include "net_wire.h"
#include "tally.h"

void Tally_New(void)
{
    memset(&gC->tally, 0, sizeof(gC->tally));
}

/* Is slot i the only one of those who play with the most of n? */
static int Alone(const unsigned short *n, int i)
{
    int k;

    if (!n[i]) return 0;
    for (k = 0; k < MAX_PLAYERS; k++)
        if (k != i && gC->a[k].kind != KIND_NONE && n[k] >= n[i]) return 0;
    return 1;
}

int Tally_Award(int i)
{
    const Tally *t = &gC->tally;
    unsigned short knocks[MAX_PLAYERS], gentle[MAX_PLAYERS];
    int k;

    if (gC->a[i].kind == KIND_NONE) return AWARD_NONE;
    for (k = 0; k < MAX_PLAYERS; k++) {
        knocks[k] = t->matchKnocks[k];
        gentle[k] = (unsigned short)!t->matchKnocks[k];
    }
    if (Alone(knocks, i)) return AWARD_BLASTER;
    if (Alone(t->matchCrates, i)) return AWARD_CRATES;
    if (t->first == i + 1) return AWARD_FIRST;
    for (k = 0; k < MAX_PLAYERS; k++) knocks[k] = t->matchOwn[k];
    if (knocks[i] > 1 && Alone(knocks, i)) return AWARD_OWN;
    return Alone(gentle, i) ? AWARD_GENTLE : AWARD_NONE;
}

void Tally_Close(int winner)
{
    Tally *t = &gC->tally;
    unsigned short rival = Round_Rival(winner);
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        t->knocks[i] = gC->knocks[i];
        t->crates[i] = gC->crates[i];
        t->by[i] = gC->by[i];
        t->chain[i] = gC->chain[i];
        t->matchKnocks[i] = (unsigned char)(t->matchKnocks[i] + gC->knocks[i]);
        t->matchCrates[i] =
            (unsigned short)(t->matchCrates[i] + gC->crates[i]);
        t->matchOwn[i] = (unsigned char)(t->matchOwn[i] + (t->by[i] == i));
    }
    t->why = (unsigned char)Round_Why(winner);
    i = t->why ? Round_RivalSlot(winner) : -1;
    t->rival = (unsigned char)(i < 0 ? 0 : i);
    t->than = (unsigned char)(t->why == WHY_KNOCKS ? rival >> 8
                                                   : rival & 0xFF);
}

void Tally_Put(unsigned char *m)
{
    const Tally *t = &gC->tally;
    int i;

    memcpy(m, t->knocks, MAX_PLAYERS);
    memcpy(m + MAX_PLAYERS, t->crates, MAX_PLAYERS);
    memcpy(m + MAX_PLAYERS * 2, t->matchKnocks, MAX_PLAYERS);
    for (i = 0; i < MAX_PLAYERS; i++)
        NetWire_PutU16(m + MAX_PLAYERS * 3 + i * 2, t->matchCrates[i]);
    m[MAX_PLAYERS * 5] = (unsigned char)(t->why | (t->rival << 4));
    m[MAX_PLAYERS * 5 + 1] = t->than;
    memcpy(m + MAX_PLAYERS * 5 + 2, t->by, MAX_PLAYERS);
    memcpy(m + MAX_PLAYERS * 6 + 2, t->chain, MAX_PLAYERS);
    memcpy(m + MAX_PLAYERS * 7 + 2, t->matchOwn, MAX_PLAYERS);
    m[MAX_PLAYERS * 8 + 2] = t->first;
}

void Tally_Get(const unsigned char *m)
{
    Tally *t = &gC->tally;
    int i;

    memcpy(t->knocks, m, MAX_PLAYERS);
    memcpy(t->crates, m + MAX_PLAYERS, MAX_PLAYERS);
    memcpy(t->matchKnocks, m + MAX_PLAYERS * 2, MAX_PLAYERS);
    for (i = 0; i < MAX_PLAYERS; i++)
        t->matchCrates[i] = NetWire_GetU16(m + MAX_PLAYERS * 3 + i * 2);
    t->why = (unsigned char)(m[MAX_PLAYERS * 5] & 0x0F);
    if (t->why > WHY_LOT) t->why = WHY_NONE;
    t->rival = (unsigned char)((m[MAX_PLAYERS * 5] >> 4) % MAX_PLAYERS);
    t->than = m[MAX_PLAYERS * 5 + 1];
    memcpy(t->matchOwn, m + MAX_PLAYERS * 7 + 2, MAX_PLAYERS);
    t->first = (unsigned char)(m[MAX_PLAYERS * 8 + 2] % (MAX_PLAYERS + 1));
    for (i = 0; i < MAX_PLAYERS; i++) {
        t->by[i] = (unsigned char)Round_Caught(m[MAX_PLAYERS * 5 + 2 + i]);
        t->chain[i] = (unsigned char)Round_Caught(m[MAX_PLAYERS * 6 + 2 + i]);
    }
}

void Tally_Holds(int slot, unsigned char *v)
{
    const Actor *a = &gC->a[slot];

    v[0] = a->range;
    v[1] = a->bombsMax;
    v[2] = a->speed;
    v[3] = a->shields;
    v[4] = a->pierce;
    v[5] = a->kick;
}
