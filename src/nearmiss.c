/*
 * nearmiss.c -- See nearmiss.h.
 */
#include "nearmiss.h"
#include <string.h>

/* Places kept of each player, STEP ticks apart or a frame apart on a slow
 * machine: enough to reach NEAR_AGO ticks back. */
#define KEPT    6
#define STEP    3

/* A ring of the places of all the players at once: `head` is the newest. */
static struct {
    unsigned short at[KEPT];                    /* when it was */
    short          x[KEPT][MAX_PLAYERS], y[KEPT][MAX_PLAYERS];
    unsigned short fire[MAP_ROWS];              /* as at the last blast */
    unsigned short now, bombs;                  /* ticks; Core's bombSeq */
    short          head, since, rest;
} n;

/* A player stands on the tile nearest to it. */
#define TILE_AT(x) (((x) + UNIT / 2) / UNIT)

void Near_Reset(void)
{
    int k;

    memset(&n, 0, sizeof(n));
    for (k = 0; k < KEPT; k++)
        n.at[k] = (unsigned short)(0 - (NEAR_AGO + 1));
}

/* The flames that the last blast had not: bit c of fresh[r].  Flames come
 * only with a bomb that goes, so the field is looked at only when the bombs
 * have changed. */
static int NewFire(const Core *c, unsigned short *fresh)
{
    int row, col, any = 0;

    if (!c->lit) memset(n.fire, 0, sizeof(n.fire));
    if (c->bombSeq == n.bombs) return 0;
    n.bombs = c->bombSeq;
    for (row = 0; row < MAP_ROWS; row++) {
        unsigned short now = 0;

        if (c->lit & (1 << row))
            for (col = 0; col < MAP_COLS; col++)
                if (c->flameT[row][col]) now |= (unsigned short)(1 << col);
        fresh[row] = (unsigned short)(now & ~n.fire[row]);
        n.fire[row] = now;
        any |= fresh[row];
    }
    return any != 0;
}

static void Remember(const Core *c, short dt)
{
    const Actor *a = c->a;
    short *x, *y, i;

    n.now = (unsigned short)(n.now + dt);
    n.since = (short)(n.since + dt);
    if (n.since < STEP) return;
    n.since = 0;
    n.head = (short)(n.head + 1 < KEPT ? n.head + 1 : 0);
    n.at[n.head] = n.now;
    x = n.x[n.head];
    y = n.y[n.head];
    for (i = MAX_PLAYERS; i > 0; i--, a++) {
        *x++ = a->x;            /* which tile that is, only when asked */
        *y++ = a->y;
    }
}

/* Is there a bit of `mask` within `by` tiles of (col, row)? */
static int Within(const unsigned short *mask, int col, int row, int by)
{
    int r, k;

    for (r = row - by; r <= row + by; r++) {
        if (r < 0 || r >= MAP_ROWS) continue;
        for (k = col - by; k <= col + by; k++)
            if (k >= 0 && k < MAP_COLS && (mask[r] & (1 << k))) return 1;
    }
    return 0;
}

static int GotAway(const Core *c, int slot, const unsigned short *fresh)
{
    const Actor *a = &c->a[slot];
    int col, row, k;

    if (a->kind == KIND_NONE || !a->alive || a->safeT > 0) return 0;
    col = TILE_AT(a->x);
    row = TILE_AT(a->y);
    if (Within(n.fire, col, row, 0) || !Within(fresh, col, row, 1)) return 0;
    for (k = 0; k < KEPT; k++)
        if ((unsigned short)(n.now - n.at[k]) <= NEAR_AGO &&
            Within(fresh, TILE_AT(n.x[k][slot]), TILE_AT(n.y[k][slot]),
                   0)) return 1;
    return 0;
}

int Near_Tick(const Core *c, short dt)
{
    unsigned short fresh[MAP_ROWS];
    int i, pick = -1;

    n.rest = (short)(n.rest > dt ? n.rest - dt : 0);
    /* before this frame's places: one left this frame counts as left now */
    if (NewFire(c, fresh) && !n.rest) {
        for (i = 0; i < MAX_PLAYERS; i++) {
            if (!GotAway(c, i, fresh)) continue;
            if (pick < 0 || (c->a[i].ip == c->myIp &&
                             c->a[i].kind == KIND_HUMAN)) pick = i;
        }
        if (pick >= 0) n.rest = NEAR_REST;
    }
    Remember(c, dt);
    return pick;
}
