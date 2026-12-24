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

void Tally_Close(int winner)
{
    Tally *t = &gC->tally;
    unsigned short rival = Round_Rival(winner);
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        t->knocks[i] = gC->knocks[i];
        t->crates[i] = gC->crates[i];
        t->matchKnocks[i] = (unsigned char)(t->matchKnocks[i] + gC->knocks[i]);
        t->matchCrates[i] =
            (unsigned short)(t->matchCrates[i] + gC->crates[i]);
    }
    t->why = (unsigned char)Round_Why(winner);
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
    m[MAX_PLAYERS * 5] = t->why;
    m[MAX_PLAYERS * 5 + 1] = t->than;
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
    t->why = (unsigned char)(m[MAX_PLAYERS * 5] <= WHY_LOT
                                 ? m[MAX_PLAYERS * 5] : WHY_NONE);
    t->than = m[MAX_PLAYERS * 5 + 1];
}
