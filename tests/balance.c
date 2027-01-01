/*
 * balance.c -- How do rounds between bots go?  Not part of `check`:
 * `make -C tests balance` plays every skill level on every map with 2, 3 and
 * 4 players, one machine, and prints a table.
 *
 *   BALANCE_ROUNDS=n  rounds per cell (default 200)
 *   BALANCE_DT=n      ticks per frame (default 2, the SDL client; 5 is about
 *                     what an SE manages)
 *   BALANCE_IDLE=1    one player is a human who never touches a key
 *   BALANCE_PEOPLE=1  every player counts as a person (the bot brain still
 *                     plays them), so nothing hurries a round along
 *
 * The second table is about the first one out: how long it then sits until
 * the round is over, and which seat wins.
 */
#include "core.h"
#include "tilemap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LENGTHS 16384

/* Why nobody won.  The last two go in one tick, or the one left over follows
 * before the round has settled.  No clock ends a round in a draw. */
enum { DRAW_BLAST, DRAW_WALLS, DRAW_MIXED, DRAW_AFTER_BOMB, DRAW_AFTER_WALL,
       DRAW_KINDS };

typedef struct {
    long rounds, draws, walls;      /* walls: ended by the closing spiral */
    long kills, selfKills, crushed; /* how each death happened */
    long reached;                   /* rounds that got to sudden death */
    long why[WHY_LOT + 1];          /* what decided a round walls tied */
    long drawn[DRAW_KINDS];         /* what the last death of a draw was */
    long band;                      /* decided by bombs in 45 to 100 s */
    long crates;                    /* left standing at the end */
    long shields;                   /* shields spent saving a life */
    long n;
    short secs[LENGTHS];
    short waits[LENGTHS];           /* seconds the first one out sat */
    long wn, seat[MAX_PLAYERS];     /* rounds with one out; wins by seat */
} Stats;

static Stats *st;
static int idle, people;
static long firstDeath;             /* 0 while everybody is in */
static long started;                /* the clock may be moved: not this */
static unsigned char owners[MAP_ROWS][MAP_COLS];  /* whose flame: bit a slot */
static long lastDeath, prevDeath;
static int lastByWall, prevByWall;

/* A death report: who did it? */
static void Death(int slot)
{
    const Actor *a = &gC->a[slot];
    int c, r, col = a->x / UNIT, row = a->y / UNIT, own = 0, others = 0;

    for (r = row; r <= row + 1 && r < MAP_ROWS; r++) {
        for (c = col; c <= col + 1 && c < MAP_COLS; c++) {
            int dx = a->x - c * UNIT, dy = a->y - r * UNIT;
            if (!gC->flameT[r][c] || dx <= -(UNIT - HIT_INSET) || dx >= UNIT - HIT_INSET ||
                dy <= -(UNIT - HIT_INSET) || dy >= UNIT - HIT_INSET)
                continue;
            if (owners[r][c] & (1 << slot)) own = 1;
            if (owners[r][c] & ~(1 << slot)) others = 1;
        }
    }
    prevDeath = lastDeath;
    prevByWall = lastByWall;
    lastDeath = gC->now;
    if (firstDeath == 0) firstDeath = gC->now;
    lastByWall = !own && !others;
    if (others) st->kills++;
    else if (own) st->selfKills++;
    else st->crushed++;
}

/* The one machine sends to nobody; what it would send says what happened. */
void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    static const int kDC[4] = { 0, 0, -1, 1 }, kDR[4] = { -1, 1, 0, 0 };
    const unsigned char *m = (const unsigned char *)data;
    int d, i, c, r;

    (void)ip;
    (void)len;
    if (type == MSG_KILLED) Death(m[2]);
    if (type != MSG_BLAST) return;
    for (d = -1; d < 4; d++) {
        for (i = d < 0 ? 0 : 1; i <= (d < 0 ? 0 : m[6 + d]); i++) {
            c = m[3] + (d < 0 ? 0 : kDC[d] * i);
            r = m[4] + (d < 0 ? 0 : kDR[d] * i);
            if (!gC->flameT[r][c]) owners[r][c] = 0;
            owners[r][c] |= (unsigned char)(1 << (m[2] / BOMBS_PER_SLOT));
        }
    }
}

/* Fresh flames forget who lit the old ones. */
static void ForgetFlames(void)
{
    int c, r;

    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (!gC->flameT[r][c]) owners[r][c] = 0;
        }
    }
}

static int DrawKind(void)
{
    if (lastDeath != prevDeath)
        return lastByWall ? DRAW_AFTER_WALL : DRAW_AFTER_BOMB;
    if (lastByWall != prevByWall) return DRAW_MIXED;
    return lastByWall ? DRAW_WALLS : DRAW_BLAST;
}

static void EndOfRound(void)
{
    int c, r;
    long secs = (lastDeath - started) / 60;

    st->rounds++;
    st->why[Round_Why(gC->winner)]++;
    if (gC->winner == WINNER_DRAW) {
        st->draws++;
        st->drawn[DrawKind()]++;
    }
    if (lastByWall) st->walls++;
    else if (secs >= 45 && secs <= 100) st->band++;
    if (gC->closed) st->reached++;
    for (c = 0; c < MAX_PLAYERS; c++) st->shields += gC->a[c].broken;
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (gC->map.tiles[r][c] == TILE_BLOCK) st->crates++;
        }
    }
    if (st->n < LENGTHS) st->secs[st->n++] = (short)secs;
    if (firstDeath != 0 && st->wn < LENGTHS)
        st->waits[st->wn++] = (short)((gC->now - firstDeath) / 60);
    if (gC->winner != WINNER_DRAW) st->seat[gC->winner]++;
    firstDeath = 0;
}

/* Every seat taken by a person at this machine. */
static void AllPeople(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) {
        if (gC->a[i].kind != KIND_BOT) continue;
        gC->a[i].kind = KIND_HUMAN;
        gC->a[i].ip = gC->myIp;
    }
}

static void Play(int level, int map, int players, long rounds, short dt)
{
    long now = 1000, seed = 1;
    int phase = PHASE_OFF;

    while (st->rounds < rounds) {
        if (gC->phase == PHASE_OFF || gC->phase == PHASE_LOBBY) {
            Session_Init(0x0A000002UL, "b", 1,
                         (unsigned long)(seed++ * 7919 + level * 97 +
                                         map * 31 + players));
            gC->bots = (unsigned char)(players - 1);
            gC->botLevel = (unsigned char)level;
            gC->mapId = (unsigned char)map;
            gC->bestOf = 5;
            gC->autopilot = (unsigned char)!idle;
            gC->now = now;
            Session_EnterLobby();
            gC->ready = 1;
            phase = PHASE_LOBBY;
        }
        now += dt;
        Session_Tick(now, dt);
        if (people && gC->phase == PHASE_WAIT) AllPeople();
        ForgetFlames();
        if (gC->phase == PHASE_SCORE && phase == PHASE_PLAY)
            EndOfRound();
        if (gC->phase == PHASE_PLAY && phase != PHASE_PLAY) started = gC->now;
        if (gC->phase == PHASE_SCORE || gC->phase == PHASE_MATCH)
            Session_Continue();
        phase = gC->phase;
        gC->events = 0;
    }
}

static int ByValue(const void *a, const void *b)
{
    return *(const short *)a - *(const short *)b;
}

static void Row(const char *label, Stats *s)
{
    long deaths = s->kills + s->selfKills + s->crushed;

    qsort(s->secs, (size_t)s->n, sizeof(s->secs[0]), ByValue);
    printf("%-16s %4d %4d %4d %4d  %4ld%% %4ld%% %4ld%% %4ld%%  %4ld%% %4ld%% "
           "%4ld%%  %5.1f  %6.2f\n", label,
           s->secs[s->n / 10], s->secs[s->n / 2], s->secs[s->n * 9 / 10],
           s->secs[s->n - 1],
           100 * s->band / s->rounds, 100 * s->walls / s->rounds,
           100 * s->reached / s->rounds, 100 * s->draws / s->rounds,
           100 * s->kills / (deaths ? deaths : 1),
           100 * s->selfKills / (deaths ? deaths : 1),
           100 * s->crushed / (deaths ? deaths : 1),
           (double)s->crates / (double)s->rounds,
           (double)s->shields / (double)s->rounds);
}

static void Add(Stats *sum, const Stats *s)
{
    long i;

    sum->rounds += s->rounds;
    sum->draws += s->draws;
    sum->walls += s->walls;
    sum->kills += s->kills;
    sum->selfKills += s->selfKills;
    sum->crushed += s->crushed;
    sum->reached += s->reached;
    sum->band += s->band;
    sum->crates += s->crates;
    sum->shields += s->shields;
    for (i = 0; i < s->n && sum->n < LENGTHS; i++)
        sum->secs[sum->n++] = s->secs[i];
    for (i = 0; i < s->wn && sum->wn < LENGTHS; i++)
        sum->waits[sum->wn++] = s->waits[i];
    for (i = 0; i < MAX_PLAYERS; i++) sum->seat[i] += s->seat[i];
    for (i = 0; i < DRAW_KINDS; i++) sum->drawn[i] += s->drawn[i];
    for (i = 0; i <= WHY_LOT; i++) sum->why[i] += s->why[i];
}

static void Whys(const char *label, const Stats *s)
{
    printf("%-16s %5.1f%% %5.1f%% %5.1f%%\n", label,
           100.0 * s->why[WHY_KNOCKS] / s->rounds,
           100.0 * s->why[WHY_CRATES] / s->rounds,
           100.0 * s->why[WHY_LOT] / s->rounds);
}

/* Shares of all rounds, not of the draws. */
static void Draws(const char *label, const Stats *s)
{
    int i;

    printf("%-16s %5.1f%% ", label, 100.0 * s->draws / s->rounds);
    for (i = 0; i < DRAW_KINDS; i++)
        printf(" %5.1f%%", 100.0 * s->drawn[i] / s->rounds);
    printf("\n");
}

static void Waits(const char *label, Stats *s)
{
    long i, over = 0;

    if (s->wn == 0) return;
    qsort(s->waits, (size_t)s->wn, sizeof(s->waits[0]), ByValue);
    for (i = 0; i < s->wn; i++) over += s->waits[i] > 60;
    printf("%-16s %4d %4d %4d  %4ld%%   %4ld%% %4ld%% %4ld%% %4ld%%\n", label,
           s->waits[s->wn / 2], s->waits[s->wn * 9 / 10],
           s->waits[s->wn - 1], 100 * over / s->wn,
           100 * s->seat[0] / s->rounds, 100 * s->seat[1] / s->rounds,
           100 * s->seat[2] / s->rounds, 100 * s->seat[3] / s->rounds);
}

int main(void)
{
    static const char *kLevel[3] = { "easy", "normal", "hard" };
    static Stats cell, sum, whole;
    const char *e;
    long rounds = 200;
    short dt = 2;
    int level, map, players, i;
    static Stats kept[12];
    char label[32], names[12][32];
    int nkept = 0;

    if ((e = getenv("BALANCE_ROUNDS")) != 0) rounds = atol(e);
    if ((e = getenv("BALANCE_DT")) != 0) dt = (short)atoi(e);
    idle = (e = getenv("BALANCE_IDLE")) != 0 && atoi(e);
    people = (e = getenv("BALANCE_PEOPLE")) != 0 && atoi(e);
    printf("%ld rounds a row, %d ticks a frame, %s\n", rounds, dt,
           idle ? "one idle human" : people ? "all count as people"
                                            : "bots only");
    printf("                 seconds (p10/50/90/max)  bombs  wall  s.d. draw   "
           "deaths by            crates shields\n");
    printf("level map players                    45-100  ends  seen        "
           "rival  self  wall    left\n");
    for (level = 0; level < 3; level++) {
        memset(&whole, 0, sizeof(whole));
        for (players = 2; players <= 4; players++) {
            memset(&sum, 0, sizeof(sum));
            for (map = 0; map < MAP_COUNT; map++) {
                memset(&cell, 0, sizeof(cell));
                st = &cell;
                gC->phase = PHASE_OFF;
                Play(level, map, players, rounds, dt);
                sprintf(label, "%-6s %d %d", kLevel[level], map, players);
                Row(label, &cell);
                Add(&sum, &cell);
                Add(&whole, &cell);
            }
            sprintf(label, "%-6s all %d", kLevel[level], players);
            Row(label, &sum);
            strcpy(names[nkept], label);
            kept[nkept++] = sum;
        }
        sprintf(label, "%-6s total", kLevel[level]);
        Row(label, &whole);
    }
    printf("\n                 first out waits (s)        wins by seat\n"
           "level     players   50   90  max  >60s      1    2    3    4\n");
    for (i = 0; i < nkept; i++) Waits(names[i], &kept[i]);
    printf("\n                  draws   same tick            one left, then\n"
           "level     players        blast walls  both   bomb  wall\n");
    for (i = 0; i < nkept; i++) Draws(names[i], &kept[i]);
    printf("\n                 tied by walls, decided by\n"
           "level     players knocks crates   lot\n");
    for (i = 0; i < nkept; i++) Whys(names[i], &kept[i]);
    return 0;
}
