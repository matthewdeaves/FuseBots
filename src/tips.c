/*
 * tips.c -- What a player is told in play.  See tips.h.
 */
#include <string.h>
#include "core.h"
#include "tally.h"
#include "tips.h"

static unsigned char gWas[MAX_PLAYERS][POWERS];
static unsigned char gSeen[MAX_PLAYERS][8];     /* see Same */
static unsigned char gTold;             /* a bit for each power-up */
static unsigned char gLaid;             /* and for each player's bomb key */
static const char *gTip;
static short gLeft;                     /* ticks of it */

#ifdef BT_HOST_TEST
void Tips_Forget(void)
{
    memset(gWas, 0, sizeof(gWas));
    memset(gSeen, 0, sizeof(gSeen));
    gTold = gLaid = 0;
    gLeft = 0;
}
#endif

static int Here(const Actor *a)
{
    return a->kind == KIND_HUMAN && a->ip == gC->myIp;
}

/* What slot i holds that it did not a frame ago; between rounds, only what it
 * holds. */
static void Look(int i, int play)
{
    static const char *const kTip[POWERS] = {
        "Flame: your blasts reach farther", "Bomb: you can lay one more",
        "Speed: you walk faster", "Shield: it saves you from one hit",
        "Pierce: your blasts go through crates",
        "Kick: walk into a bomb to kick it"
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

short Tips_Key(void)
{
    short i;

    if (gLaid == 3 || gC->phase != PHASE_PLAY || gC->autopilot ||
        gC->now - gC->playStart < TIP_IDLE)
        return 0;
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];

        if (Here(a) && a->alive && !(gLaid & (1 << (a->localIdx & 1))))
            return (short)((a->localIdx & 1) + 1);
    }
    return 0;
}

/* Whether slot i's powers are as they were: asked in every picture, and a
 * 68000 is slow to look at each. */
static int Same(int i)
{
    const Actor *a = &gC->a[i];
    unsigned char *w = gSeen[i];

    if (w[0] == a->range && w[1] == a->bombsMax && w[2] == a->speed &&
        w[3] == a->pierce && w[4] == a->kick && w[5] == a->shields &&
        w[6] == a->broken && w[7] == gC->phase) return 1;
    w[0] = a->range;
    w[1] = a->bombsMax;
    w[2] = a->speed;
    w[3] = a->pierce;
    w[4] = a->kick;
    w[5] = a->shields;
    w[6] = a->broken;
    w[7] = gC->phase;
    return 0;
}

const char *Tips_Step(short ticks)
{
    int play = gC->phase == PHASE_PLAY;
    short i;

    for (i = 0; i < MAX_PLAYERS; i++)
        if (Here(&gC->a[i]) && !Same(i)) Look(i, play);
    if (!play) return NULL;
    if (gC->inBomb[0]) gLaid |= 1;
    if (gC->inBomb[1]) gLaid |= 2;
    if (gLeft <= 0) return NULL;
    gLeft = (short)(gLeft - ticks);
    return gTip;
}
