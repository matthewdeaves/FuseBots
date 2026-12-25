/*
 * tips.c -- What a player is told in play.  See tips.h.
 */
#include <string.h>
#include "core.h"
#include "tally.h"
#include "tips.h"

static unsigned char gWas[MAX_PLAYERS][POWERS];
static unsigned char gTold;             /* a bit for each power-up */
static unsigned char gLaid;             /* and for each player's bomb key */
static const char *gTip;
static short gLeft;                     /* ticks of it */

void Tips_Forget(void)
{
    memset(gWas, 0, sizeof(gWas));
    gTold = gLaid = 0;
    gLeft = 0;
}

static int Here(const Actor *a)
{
    return a->kind == KIND_HUMAN && a->ip == gC->myIp;
}

/* What slot i holds that it did not a frame ago; between rounds, only what it
 * holds. */
static void Look(int i, int play)
{
    static const char *const kTip[POWERS] = {
        "FLAME: longer blasts", "BOMB: one more at a time",
        "SPEED: walk faster", "SHIELD: takes one hit",
        "PIERCE: blasts go through crates", "KICK: walk into a bomb"
    };
    unsigned char now[POWERS];
    short k;

    Tally_Holds(i, now);
    for (k = 0; k < POWERS; k++) {
        if (play && now[k] > gWas[i][k] && !(gTold & (1 << k))) {
            gTold |= (unsigned char)(1 << k);
            gTip = kTip[k];
            gLeft = TIP_TICKS;
        }
        gWas[i][k] = now[k];
    }
}

/* The key of whoever here plays and has yet to find it. */
static const char *Key(void)
{
    static const char *const kKey[2] = {
        "Space lays a bomb", "Tab lays a bomb"
    };
    short i;

    if (gLaid == 3 || gC->now - gC->playStart < TIP_IDLE || gC->autopilot)
        return NULL;
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];

        if (Here(a) && a->alive && !(gLaid & (1 << (a->localIdx & 1))))
            return kKey[a->localIdx & 1];
    }
    return NULL;
}

const char *Tips_Step(short ticks)
{
    int play = gC->phase == PHASE_PLAY;
    short i;

    for (i = 0; i < MAX_PLAYERS; i++)
        if (Here(&gC->a[i])) Look(i, play);
    if (!play) return NULL;
    if (gC->inBomb[0]) gLaid |= 1;
    if (gC->inBomb[1]) gLaid |= 2;
    if (gLeft <= 0) return Key();
    gLeft = (short)(gLeft - ticks);
    return gTip;
}
