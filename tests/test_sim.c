/*
 * test_sim.c -- Several complete machines in one process on a fake network.
 *
 * Each machine is its own Core; gC is pointed at it before every call. The
 * network has latency, loses UDP (LOBBY, POS), keeps each TCP stream in order
 * but not in step with UDP, and can lose a machine (with or without a
 * disconnect event, part of its last messages delivered). Machines tick at
 * different frame rates on different clocks. Humans are played by the bot
 * brain. Whenever a round is over on several machines they must agree.
 *
 * The second part feeds random and damaged messages to every handler.
 *
 *   test_sim                    all of it
 *   test_cases                  small situations only (tests/test_cases.c)
 *   test_digest                 five matches go as they always went
 *   test_sim known              seeds that failed once
 *   test_sim matches FIRST N    N matches from that seed on
 *   test_sim served FIRST N     the same with a server as the referee
 *   test_sim wrapped FIRST N    the same, clocks and round numbers running over
 *   test_sim fuzz SEED N        N messages
 *   SIM_SEEDS=n   matches to play     SIM_FUZZ=n   fuzzed messages
 *   SIM_SEED=n    first seed          SIM_TRACE=1  print every round
 */
#include "core.h"
#include "net_wire.h"
#include "tilemap.h"
#include "test_util.h"
#include "input_order.h"
#include "spark.h"
#include <stdlib.h>
#include <string.h>

#define MAXM        5       /* four that play, and a server */
#define QUEUE_MAX   4096
#define MATCH_LIMIT 200000L
#define ROUNDS_MAX  64
#define NEVER       0x7FFFFFFFL

typedef struct {
    long          at;
    unsigned long order;
    int           src, dst, len, kind;     /* kind: 0 message, 1 peer down */
    unsigned char type;
    unsigned char data[MSG_MAXLEN];
} Packet;

typedef struct {
    int           seen;
    unsigned char winner, closed;
    unsigned char scores[MAX_PLAYERS];
    unsigned char kind[MAX_PLAYERS], colour[MAX_PLAYERS];
    unsigned long ip[MAX_PLAYERS];
    unsigned char destroyed[MASK_BYTES], taken[MASK_BYTES];
    unsigned char powers[MAX_PLAYERS][4];  /* shields, broken, pierce, kick */
    unsigned char left[MAX_PLAYERS];       /* owner dropped, as seen here */
} Snap;

static int slowOnly;  /* SIM_SLOW: every machine an SE, referees too */
static int longFrames; /* SIM_LONG: one machine at 2 to 3 frames a second */

static Core cores[MAXM];
static int nm, cur;
/* Clocks and round numbers run over early in the match; the clocks only where
 * a long has 32 bits (tests/long32.h). */
static int wrapped;
static long tStill;                 /* matches without one, by early crashes */
static long posSent;                /* POS messages in this match */
static long tOver;
static long tServed; /* ... and its rounds */
static int served;   /* the last machine is a server, which has no seat */

static int IsServer(int i)
{
    return served && i == nm - 1;
}

/* The speed class a simulated machine joins with. */
static int Class(int i, int drawn)
{
    if (IsServer(i)) return CLASS_SERVER;
    return slowOnly ? 0 : drawn;
}

static int alive[MAXM], linked[MAXM][MAXM];
static int period[MAXM];
static long offset[MAXM], joinAt[MAXM], failAt[MAXM], readyAt[MAXM], leaveAt;
static int failSilent[MAXM], leaver;
static long t_now;
static Packet queue[QUEUE_MAX];
static int nq;
static unsigned long sends, lastTcp[MAXM][MAXM];
static unsigned long simRng;
static int latency, jitter, lossPct;
static Snap snap[ROUNDS_MAX][MAXM];
static unsigned short firstRound;
static unsigned long seedNow;
static int tracing;

/* When each machine started each round, in matches without trouble. */
static long startedAt[ROUNDS_MAX][MAXM], countFrom[MAXM];
static unsigned long countBy[MAXM];
static int clean, prevPhase[MAXM];

/* a cut link between two live machines, and a crashed one coming back */
static long partAt, healAt, backAt;
static int partA, partB, partSilent, back, partitioned;

/* totals, to show the scenarios really happen */
static long tMatches, tRounds, tCompared, tCrash, tSilent, tLate, tLatePlayed,
            tLeave, tSudden, tDraw, tTakeover, tPickups, tPart, tHeal, tBack, tRegroup, tWatched, tStarts, tCounted, tShield, tPierce, tWarned, tSkipped,
            worstSkew;

static int Rnd(int n)
{
    simRng = (simRng * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
    return (int)((simRng >> 16) % (unsigned long)n);
}

static unsigned long Ip(int i)
{
    return 0x0A000002UL + (unsigned long)i;
}

static void Use(int i)
{
    cur = i;
    gC = &cores[i];
}

static Packet *Push(void)
{
    if (nq >= QUEUE_MAX) {
        printf("  FAIL: simulator queue full (seed %lu)\n", seedNow);
        exit(1);
    }
    queue[nq].order = ++sends;
    return &queue[nq++];
}

/* What passes between the machines while `counting`, by sender and receiver. */
static int counting;
static long nMsg[MAXM][MAXM][MSG_LAST + 1], nByte[MAXM][MAXM];

/* A machine of another protocol version, or -1. It and the others see each
 * other's version one lower, in the two messages that carry it. */
static int otherVersion = -1;

static void Version(Packet *p)
{
    if ((p->src == otherVersion) != (p->dst == otherVersion) &&
        (p->type == MSG_LOBBY || p->type == MSG_START))
        p->data[0] = (unsigned char)(p->data[0] - 1);
}

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    int d, fast = type == MSG_LOBBY || type == MSG_POS;
    Packet *p;
    long at;

    CHECK(len >= 0 && len <= MSG_MAXLEN, "message fits");
    if (len < 0 || len > MSG_MAXLEN) return;
    for (d = 0; d < nm; d++) {
        if (d == cur || !alive[d] || !linked[cur][d]) continue;
        if (ip && ip != Ip(d)) continue;
        posSent += type == MSG_POS;
        if (counting) {
            nMsg[cur][d][type]++;
            nByte[cur][d] += len;
        }
        if (fast && Rnd(100) < lossPct) continue;
        at = t_now + latency + Rnd(jitter + 1);
        if (!fast) {
            if (at < (long)lastTcp[cur][d]) at = (long)lastTcp[cur][d];
            lastTcp[cur][d] = (unsigned long)at;
        }
        p = Push();
        p->at = at;
        p->src = cur;
        p->dst = d;
        p->kind = 0;
        p->type = type;
        p->len = len;
        memcpy(p->data, data, (size_t)len);
        Version(p);
    }
}

/* Deliver everything due, in time then sending order. */
static void Deliver(void)
{
    for (;;) {
        static Packet p;
        int i, best = -1;

        for (i = 0; i < nq; i++) {
            if (queue[i].at > t_now) continue;
            if (best < 0 || queue[i].at < queue[best].at ||
                (queue[i].at == queue[best].at &&
                 queue[i].order < queue[best].order))
                best = i;
        }
        if (best < 0) return;
        p = queue[best];
        queue[best] = queue[--nq];
        if (!alive[p.dst]) continue;
        Use(p.dst);
        if (p.kind) {
            linked[p.dst][p.src] = linked[p.src][p.dst] = 0;
            Session_PeerDown(Ip(p.src));
        } else {
            Session_Message(Ip(p.src), p.type, p.data, p.len,
                            t_now + offset[p.dst]);
        }
    }
}

static void Connect(int i, int j)
{
    static const char *const names[MAXM] = { "A", "B", "C", "D", "E" };

    linked[i][j] = linked[j][i] = 1;
    Use(i);
    Session_PeerUp(Ip(j), names[j], t_now + offset[i]);
    Use(j);
    Session_PeerUp(Ip(i), names[i], t_now + offset[j]);
}

/* Machine i stops. Each other machine got a random part of what was on the
 * way; unless it went silently, its connection then drops. */
static void Crash(int i)
{
    if (tracing) printf("  t=%ld m%d crashes, silent %d\n", t_now, i, failSilent[i]);
    int d, k;

    alive[i] = 0;
    for (d = 0; d < nm; d++) {
        long cut;
        Packet *p;

        if (d == i || !linked[i][d]) continue;
        cut = t_now + Rnd(latency + jitter + 2);
        for (k = 0; k < nq; k++) {
            if (queue[k].src == i && queue[k].dst == d && queue[k].at > cut)
                queue[k--] = queue[--nq];
        }
        if (failSilent[i]) continue;
        p = Push();
        p->at = cut + Rnd(20);
        p->src = i;
        p->dst = d;
        p->kind = 1;
        p->len = 0;
    }
}

static void Join(int i)
{
    int j;

    alive[i] = 1;
    for (j = 0; j < nm; j++) {
        if (j != i && alive[j]) Connect(i, j);
    }
    Use(i);
    Session_EnterLobby();
    readyAt[i] = t_now + 150 + Rnd(100);
}

/* Do I play this slot? */
static int Mine(int slot)
{
    unsigned char mine[MAX_PLAYERS];

    Session_Mine(mine);
    return mine[slot];
}

/* While the count runs nobody of mine moves or drops a bomb, the numbers go
 * 3, 2, 1, and play starts after exactly the time they take. */
static void Counting(int i)
{
    int k, n;
    short num = Session_Countdown();
    long step = gC->matchRound <= 1 ? COUNT_STEP_FIRST : COUNT_STEP;

    /* a better START for the same round counts again from three */
    if (gC->startedBy != countBy[i]) countFrom[i] = 0;
    countBy[i] = gC->startedBy;
    CHECK(num >= 0 && num <= 3, "countdown range");
    CHECK(num == 0 || gC->phase == PHASE_WAIT, "countdown only while waiting");
    if (gC->phase == PHASE_WAIT) {
        if (num && !countFrom[i]) {
            CHECK_EQ(num, 3, "count begins at three");
            countFrom[i] = t_now;
        }
        for (k = 0; k < MAX_PLAYERS; k++) {
            if (gC->a[k].kind == KIND_NONE || !Mine(k)) continue;
            short at = (short)Round_Place(k);

            CHECK(gC->a[k].x == TileMap_GetSpawnCol(at) * UNIT &&
                  gC->a[k].y == TileMap_GetSpawnRow(at) * UNIT,
                  "nobody moves during the count");
            for (n = 0; n < MAX_BOMBS; n++)
                CHECK(!gC->bombs[n].on || n / 8 != k,
                      "nobody drops a bomb during the count");
        }
    } else if (gC->phase == PHASE_PLAY && prevPhase[i] == PHASE_WAIT) {
        n = (unsigned short)(gC->round - firstRound);
        if (countFrom[i]) {
            tCounted++;
            CHECK(t_now - countFrom[i] >= 3 * step - period[i] &&
                  t_now - countFrom[i] <= 3 * step + period[i],
                  "the count takes its time");
        }
        if (n < ROUNDS_MAX) startedAt[n][i] = t_now;
    }
    if (gC->phase != PHASE_WAIT) countFrom[i] = 0;
    prevPhase[i] = gC->phase;
}

/* A START takes one trip and the last READY another. */
static void CheckStarts(void)
{
    int r, i;
    long lo, hi, allow;
    int worst = 0;

    for (i = 0; i < nm; i++) {
        if (period[i] > worst) worst = period[i];
    }
    allow = 2 * (latency + jitter) + 2 * worst;
    for (r = 0; r < ROUNDS_MAX; r++) {
        int started = 0;

        lo = hi = 0;
        for (i = 0; i < nm; i++) {
            long at = startedAt[r][i];
            if (!at) continue;
            started++;
            if (!lo || at < lo) lo = at;
            if (at > hi) hi = at;
        }
        if (started < 2) continue;
        tStarts++;
        if (hi - lo > worstSkew) worstSkew = hi - lo;
        CHECK(hi - lo <= allow, "machines start together");
    }
}

static void Record(int i)
{
    Snap *s;
    int k, c, r, idx;

    if (gC->phase != PHASE_SCORE && gC->phase != PHASE_MATCH) return;
    idx = (unsigned short)(gC->round - firstRound);
    if (idx >= ROUNDS_MAX) return;
    s = &snap[idx][i];
    if (!s->seen && getenv("SIM_TRACE"))
        printf("  t=%ld m%d round %u winner %d over %d ref %d scores "
               "%d%d%d%d closed %d\n", t_now, i, gC->round, gC->winner,
               gC->matchOver, gC->resultRef, gC->scores[0], gC->scores[1],
               gC->scores[2], gC->scores[3], gC->closed);
    s->seen = 1;
    s->winner = gC->winner;
    s->closed = (unsigned char)gC->closed;
    for (k = 0; k < MAX_PLAYERS; k++) {
        s->scores[k] = gC->scores[k];
        s->kind[k] = gC->a[k].kind;
        s->colour[k] = gC->a[k].colour;
        s->ip[k] = gC->a[k].ip;
        s->powers[k][0] = gC->a[k].shields;
        s->powers[k][1] = gC->a[k].broken;
        s->powers[k][2] = gC->a[k].pierce;
        s->powers[k][3] = gC->a[k].kick;
        s->left[k] = gC->a[k].left;
    }
    memset(s->destroyed, 0, MASK_BYTES);
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (Map_HasBlock(c, r) &&
                gC->map.tiles[r][c] != TILE_BLOCK)
                MASK_SET(s->destroyed, r * MAP_COLS + c);
        }
    }
    memcpy(s->taken, gC->taken, MASK_BYTES);
}

/* A dropped player's shields are of no consequence: a watcher still in play
 * spends them, where a machine that already had the result does not. */
static int SamePowers(const Snap *a, const Snap *b)
{
    int k;

    for (k = 0; k < MAX_PLAYERS; k++) {
        if (!a->left[k] && !b->left[k] &&
            memcmp(a->powers[k], b->powers[k], sizeof(a->powers[k])))
            return 0;
    }
    return 1;
}

static void Differs(const char *what, int round, int i, int j)
{
    g_fails++;
    if (g_fails < 20)
        printf("  FAIL: seed %lu round %d: machines %d and %d disagree on %s\n",
               seedNow, round, i, j, what);
}

static void Invariants(void);

/* ---- Agreement during play ---- */

/* Members all noticed (5 s), two of the referee's SYNCs (4 s), margin. */
#define CONVERGE_TICKS  600

typedef struct {
    unsigned char closed, from, alive[MAX_PLAYERS], left[MAX_PLAYERS], held[MAX_PLAYERS][7];
    unsigned char tiles[MAP_ROWS][MAP_COLS], taken[MASK_BYTES];
    unsigned char bombs[MAX_BOMBS][5];
} View;

static long agreedAt, worstApart, tAgreed;
static unsigned short agreeRound;

static void Look(const Core *c, View *v)
{
    int k;

    memset(v, 0, sizeof(*v));
    v->closed = (unsigned char)c->closed;
    v->from = c->closeFrom;
    for (k = 0; k < MAP_ROWS; k++)
        memcpy(v->tiles[k], c->map.tiles[k], MAP_COLS);
    memcpy(v->taken, c->taken, MASK_BYTES);
    for (k = 0; k < MAX_PLAYERS; k++) {
        const Actor *a = &c->a[k];
        v->alive[k] = a->alive;
        v->left[k] = a->left;
        v->held[k][0] = a->range;
        v->held[k][1] = a->bombsMax;
        v->held[k][2] = a->speed;
        v->held[k][3] = a->shields;
        v->held[k][4] = a->broken;
        v->held[k][5] = a->pierce;
        v->held[k][6] = a->kick;
    }
    for (k = 0; k < MAX_BOMBS; k++) {
        const CBomb *b = &c->bombs[k];
        if (!b->on) continue;
        v->bombs[k][0] = 1;
        v->bombs[k][1] = b->col;
        v->bombs[k][2] = b->row;
        v->bombs[k][3] = b->range;
        v->bombs[k][4] = b->pierce;
    }
}

/* The referee closes a tile every half second and a follower hears of it a
 * trip later: close the last two for it before comparing. */
static void CatchUp(View *behind, const View *ahead)
{
    int k, col, row;

    if (ahead->closed - behind->closed > 2) return;
    while (behind->closed < ahead->closed) {
        Map_CloseCell(ahead->from, behind->closed++, &col, &row);
        behind->tiles[row][col] = TILE_WALL;
        for (k = 0; k < MAX_BOMBS; k++) {
            if (behind->bombs[k][1] == col && behind->bombs[k][2] == row)
                memset(behind->bombs[k], 0, sizeof(behind->bombs[k]));
        }
    }
}

/* The machines playing the newest round: 0 if there is nothing to compare
 * (fewer than two, or two of them are not connected). */
static int Playing(int *who, unsigned short *round)
{
    int i, j, n = 0;

    for (i = 0; i < nm; i++) {
        if (!alive[i] || cores[i].phase != PHASE_PLAY) continue;
        if (n && (short)(cores[i].round - *round) < 0) continue;
        if (!n || cores[i].round != *round) n = 0;
        *round = cores[i].round;
        who[n++] = i;
    }
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (!linked[who[i]][who[j]]) return 0;
        }
    }
    return n < 2 ? 0 : n;
}

/* While everyone is connected, all see the same actors, powers, bombs and map
 * at some moment in every CONVERGE_TICKS of play, whatever went before. */
static void CheckAgreement(int trouble)
{
    static View first, other;
    int who[MAXM], i, n;
    unsigned short round = 0;

    n = partitioned ? 0 : Playing(who, &round);
    if (trouble || !n || round != agreeRound) {
        agreeRound = round;
        agreedAt = t_now;
        return;
    }
    Look(&cores[who[0]], &first);
    for (i = 1; i < n; i++) {
        Look(&cores[who[i]], &other);
        CatchUp(&first, &other);
        CatchUp(&other, &first);
        if (memcmp(&first, &other, sizeof(first))) break;
    }
    if (i == n) {
        if (t_now - agreedAt > worstApart) worstApart = t_now - agreedAt;
        agreedAt = t_now;
        tAgreed++;
    } else if (t_now - agreedAt > CONVERGE_TICKS) {
        g_fails++;
        if (g_fails < 20)
            printf("  FAIL: seed %lu t=%ld: machines %d and %d apart for %d "
                   "ticks\n", seedNow, t_now, who[0], who[i], CONVERGE_TICKS);
        agreedAt = t_now;
    }
}

/* Drop what is on the way between two machines. */
static void Unplug(int a, int b)
{
    int k;

    for (k = 0; k < nq; k++) {
        if ((queue[k].src == a && queue[k].dst == b) ||
            (queue[k].src == b && queue[k].dst == a))
            queue[k--] = queue[--nq];
    }
    linked[a][b] = linked[b][a] = 0;
}

static void Partition(void)
{
    if (tracing) printf("  t=%ld cut %d-%d silent %d heal %ld\n", t_now,
                        partA, partB, partSilent, healAt);
    if (!alive[partA] || !alive[partB] || !linked[partA][partB]) return;
    tPart++;
    partitioned = 1;
    Unplug(partA, partB);
    if (partSilent) return;          /* liveness has to find out */
    Use(partA);
    Session_PeerDown(Ip(partB));
    Use(partB);
    Session_PeerDown(Ip(partA));
}

static void Heal(void)
{
    if (!partitioned || !alive[partA] || !alive[partB]) return;
    tHeal++;
    Connect(partA, partB);
}

static void Restart(int i)
{
    static const char *const names[MAXM] = { "A", "B", "C", "D", "E" };
    int d, k;

    tBack++;
    if (tracing) printf("  t=%ld m%d comes back\n", t_now, i);
    for (d = 0; d < nm; d++) {
        if (d == i) continue;
        if (linked[i][d]) {
            /* the old connection: noticed by now, or replaced unnoticed */
            Unplug(i, d);
            if (alive[d] && Rnd(2)) {
                Use(d);
                Session_PeerDown(Ip(i));
            }
        }
    }
    for (k = 0; k < nq; k++) {
        if (queue[k].src == i || queue[k].dst == i) queue[k--] = queue[--nq];
    }
    for (k = 0; k < ROUNDS_MAX; k++) snap[k][i].seen = 0;
    Use(i);
    memset(gC, 0, sizeof(*gC));
    Session_Init(Ip(i), names[i], Class(i, Rnd(4)), seedNow ^ 0x77UL);
    gC->now = t_now + offset[i];
    gC->autopilot = 1;
    failAt[i] = NEVER;
    Join(i);
}

static void Compare(void)
{
    int r, i, j;

    /* two halves cannot agree; all that is asked of them is to end well */
    if (partitioned) return;
    for (r = 0; r < ROUNDS_MAX; r++) {
        const Snap *a = 0;
        int k, first = -1;

        for (i = 0; i < nm; i++) {
            if (!snap[r][i].seen || !alive[i]) continue;
            if (!a) {
                a = &snap[r][i];
                first = i;
                tRounds++;
                tServed += snap[r][nm - 1].seen && IsServer(nm - 1);
                if (a->winner == WINNER_DRAW) tDraw++;
                if (a->closed) tSudden++;
                for (k = 0; k < MAP_CELLS; k++)
                    tPickups += MASK_GET(a->taken, k);
                for (k = 0; k < MAX_PLAYERS; k++) {
                    tShield += a->powers[k][1];
                    tPierce += a->powers[k][2];
                }
                continue;
            }
            j = i;
            tCompared++;
            g_checks++;
            if (a->winner != snap[r][j].winner) Differs("winner", r, first, j);
            if (memcmp(a->scores, snap[r][j].scores, sizeof(a->scores)))
                Differs("scores", r, first, j);
            if (memcmp(a->kind, snap[r][j].kind, sizeof(a->kind)) ||
                memcmp(a->colour, snap[r][j].colour, sizeof(a->colour)) ||
                memcmp(a->ip, snap[r][j].ip, sizeof(a->ip)))
                Differs("roster", r, first, j);
            if (memcmp(a->destroyed, snap[r][j].destroyed, MASK_BYTES))
                Differs("blocks", r, first, j);
            if (memcmp(a->left, snap[r][j].left, sizeof(a->left)))
                Differs("who left", r, first, j);
            if (!SamePowers(a, &snap[r][j])) Differs("powers", r, first, j);
        }
    }
}

static int Finished(void)
{
    int i, n = 0;

    if (back >= 0 && t_now <= backAt) return 0;
    for (i = 0; i < nm; i++) {
        if (!alive[i]) continue;
        n++;
        if (cores[i].phase > PHASE_LOBBY) return 0;
    }
    return n > 0;
}

/* After trouble, everyone who is left must be able to play together again. */
static void Regroup(void)
{
    int i, j;

    tRegroup++;
    if (tracing) printf("  t=%ld regroup\n", t_now);
    partitioned = 0;
    partAt = healAt = leaveAt = NEVER;
    memset(snap, 0, sizeof(snap));
    firstRound = 0;
    for (i = 0; i < nm; i++) {
        failAt[i] = joinAt[i] = NEVER;
        if (!alive[i]) continue;
        for (j = i + 1; j < nm; j++) {
            if (alive[j] && !linked[i][j]) Connect(i, j);
        }
        Use(i);
        Session_EnterLobby();          /* those who had gone to the menu */
        /* all ready up together, once each has heard the others are here */
        gC->ready = 0;
        Session_Changed();
        readyAt[i] = t_now + 200 + Rnd(100);
    }
}

/* Every machine still running has a seat in the new match, if seats allow. */
static void CheckSeats(void)
{
    int i, j, k, want = 0;

    for (i = 0; i < nm; i++) {
        if (alive[i]) want += cores[i].nlocal;
    }
    if (want > MAX_PLAYERS) return;
    for (i = 0; i < nm; i++) {
        if (!alive[i]) continue;
        for (j = 0; j < nm; j++) {
            int has = 0;
            if (!alive[j] || IsServer(j)) continue;
            for (k = 0; k < MAX_PLAYERS; k++) {
                if (cores[i].a[k].kind != KIND_NONE &&
                    cores[i].a[k].ip == Ip(j)) has = 1;
            }
            if (!has) {
                int m;
                g_fails++;
                for (m = 0; m < nm; m++)
                    printf("  [%d alive %d phase %d round %u watch %d n %d nl %d "
                           "slots %lu %lu %lu %lu kinds %d%d%d%d]\n", m,
                           alive[m], cores[m].phase, cores[m].round,
                           cores[m].watching, cores[m].nOrder, cores[m].nlocal,
                           cores[m].a[0].ip & 255, cores[m].a[1].ip & 255,
                           cores[m].a[2].ip & 255, cores[m].a[3].ip & 255,
                           cores[m].a[0].kind, cores[m].a[1].kind,
                           cores[m].a[2].kind, cores[m].a[3].kind);
                printf("  FAIL: seed %lu regroup: machine %d has no seat for "
                       "%d\n", seedNow, i, j);
                return;
            }
        }
    }
}

/* Every wall of sudden death lands on the tile this machine had marked: the
 * next in the spiral after the walls it knew of.  Only a pillar, already a
 * wall, goes unmarked; and the first where a machine that was the referee for a
 * moment had drawn a corner of its own. */
static void Warned(int i)
{
    static int closed[MAXM], mark[MAXM], from[MAXM];
    static unsigned short round[MAXM];
    short col, row;
    int c, r;

    if (gC->phase == PHASE_PLAY && !gC->watching && round[i] == gC->round &&
        gC->closed == closed[i] + 1 &&
        (closed[i] || gC->closeFrom == from[i])) {
        Map_CloseCell(gC->closeFrom, closed[i], &c, &r);
        if (mark[i] >= 0) {
            CHECK_EQ(mark[i], r * MAP_COLS + c, "the marked tile closed");
            tWarned++;
        } else if (closed[i]) {
            CHECK(Map_Row(gC->mMap, r)[c] == '#', "a wall unmarked");
        } else {
            CHECK(!Session_IsReferee(), "the first wall unmarked");
        }
    }
    round[i] = gC->phase == PHASE_PLAY ? gC->round : 0;
    closed[i] = gC->closed;
    from[i] = gC->closeFrom;
    mark[i] = Round_Closing(&col, &row) ? row * MAP_COLS + col : -1;
}

/* ---- The digest of a match ---- */

/* All that the rules decide, boiled down to a number: that of a few matches
 * is written down in TestDigest. */
static unsigned long digest;
static int digesting;

static void Add(long v)
{
    digest = ((digest ^ ((unsigned long)v & 0xFFFFUL)) * 16777619UL) &
             0xFFFFFFFFUL;
}

static void AddBytes(const unsigned char *b, int n)
{
    while (n-- > 0) Add(*b++);
}

static void AddActor(const Actor *a)
{
    Add(a->x);
    Add(a->y);
    Add(a->tx);
    Add(a->ty);
    Add(a->alive | a->left << 1 | a->moving << 2 | a->walks << 3 |
        a->facing << 4);
    Add(a->range | a->bombsMax << 4 | a->speed << 8);
    Add(a->pierce | a->kick << 1 | a->shields << 2 | a->broken << 8);
    Add(a->safeT);
    Add(a->deathT);
    Add(a->animT);
}

static void AddMachine(void)
{
    int i;

    Add(gC->phase | gC->watching << 4 | gC->refIdx << 5);
    Add(gC->round);
    Add(gC->events);
    Add(gC->winner);
    Add(gC->closed | gC->closeFrom << 8);
    AddBytes(gC->by, MAX_PLAYERS);
    AddBytes(gC->chain, MAX_PLAYERS);
    AddBytes(gC->scores, MAX_PLAYERS);
    AddBytes(gC->knocks, MAX_PLAYERS);
    AddBytes(gC->crates, MAX_PLAYERS);
    AddBytes(gC->taken, MASK_BYTES);
    for (i = 0; i < MAX_PLAYERS; i++) AddActor(&gC->a[i]);
    for (i = 0; i < MAX_PLAYERS; i++) {
        Add(gC->spark[i].at);
        Add(gC->shove[i].cell | gC->shove[i].mark << 8);
    }
    for (i = 0; i < MAX_BOMBS; i++) {
        const CBomb *b = &gC->bombs[i];
        if (!b->on) continue;
        Add(i | b->col << 5 | b->row << 9);
        Add(b->range | b->pierce << 4);
        Add(b->fuse);
        Add(b->slideT);
    }
    for (i = 0; i < MAP_ROWS; i++) {
        AddBytes(gC->map.tiles[i], MAP_COLS);
        AddBytes(gC->flameT[i], MAP_COLS);
        AddBytes(gC->crumbleT[i], MAP_COLS);
    }
}

static void RunMatch(unsigned long seed)
{
    int i, j, started = 0, late = -1, latePlayed = 0, lateWatched = 0;
    int regroup = 0, seated = 0;
    long limit;
    int bots, bestOf, map, level, slow;

    seedNow = seed;
    simRng = seed * 2654435761UL + 1;
    nm = 2 + Rnd(3) + served;
    memset(cores, 0, sizeof(cores));
    memset(snap, 0, sizeof(snap));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    nq = 0;
    t_now = 1000;
    latency = Rnd(3) ? Rnd(4) : Rnd(16);
    jitter = Rnd(3) ? Rnd(3) : Rnd(20);
    lossPct = Rnd(2) ? 0 : Rnd(30);
    slow = Rnd(3) == 0;
    bots = Rnd(4);
    bestOf = Rnd(4) == 0 ? 5 : Rnd(3) == 0 ? 1 : 3;
    map = Rnd(MAP_ALL + 1);
    level = Rnd(3);
    leaveAt = NEVER;
    leaver = -1;

    partitioned = 0;
    partAt = healAt = backAt = NEVER;
    back = -1;

    /* all of them: nothing may carry over from the seed before */
    for (i = 0; i < MAXM; i++) {
        joinAt[i] = failAt[i] = readyAt[i] = NEVER;
        failSilent[i] = alive[i] = 0;
    }

    for (i = 0; i < nm; i++) {
        /* one in three is an SE (24 px tiles): slow frames, last to referee.
         * The rules have no tile size in them; positions are in units. */
        period[i] = IsServer(i) ? 1 : Rnd(3) == 0 ? 6 + Rnd(5)
                                : 1 + (slow ? Rnd(8) : Rnd(3));
        offset[i] = Rnd(30000);
        /* the clocks run over in the match, or have before it */
        if (wrapped) offset[i] = (long)((seed & 1 ? 0x7FFFFFFFUL
                                                  : 0x80010000UL) - Rnd(4000));
        if (longFrames && i == 0) period[i] = 18 + Rnd(13);
        joinAt[i] = failAt[i] = readyAt[i] = NEVER;
        failSilent[i] = 0;
        alive[i] = 1;
    }
    if (nm - served > 2 && Rnd(3) == 0) {
        late = nm - 1 - served;
        alive[late] = 0;
        joinAt[late] = t_now + 200 + Rnd(1500);
        tLate++;
    }
    if (Rnd(2) == 0) {
        i = Rnd(nm);
        if (i != late) {
            failAt[i] = t_now + 100 + Rnd(Rnd(2) ? 800 : 4000);
            failSilent[i] = Rnd(3) == 0;
        }
    } else if (Rnd(4) == 0) {
        leaver = Rnd(nm);
        leaveAt = t_now + 100 + Rnd(2000);
    }

    for (i = 0; i < nm && failAt[i] == NEVER; i++) {
    }
    if (i < nm) {
        for (i = 0; i < nm; i++) {
            if (failAt[i] != NEVER && Rnd(2)) {
                back = i;
                backAt = failAt[i] + 20 + Rnd(Rnd(2) ? 200 : 2000);
            }
        }
    } else if (Rnd(3) == 0) {
        partA = Rnd(nm);
        partB = (partA + 1 + Rnd(nm - 1)) % nm;
        partAt = t_now + 100 + Rnd(3000);
        partSilent = Rnd(2);
        if (Rnd(2)) healAt = partAt + 30 + Rnd(Rnd(2) ? 400 : 3000);
    }

    for (i = 0; i < nm; i++) {
        Use(i);
        Session_Init(Ip(i), "m", Class(i, period[i] >= 6 ? 0 : 1 + Rnd(3)),
                     seed + (unsigned long)i);
        gC->now = t_now + offset[i];
        if (wrapped) gC->round = (unsigned short)(0xFFFF - Rnd(3));
        /* now and then a player who only mashes keys */
        gC->autopilot = (unsigned char)(Rnd(6) != 0);
        gC->nlocal = (unsigned char)(IsServer(i) ? 0 : Rnd(5) == 0 ? 2 : 1);
        gC->bestOf = (unsigned char)bestOf;
        gC->bots = (unsigned char)(bots + IsServer(i));
        gC->mapId = (unsigned char)map;
        gC->botLevel = (unsigned char)level;
    }
    for (i = 0; i < nm; i++) {
        for (j = i + 1; j < nm; j++) {
            if (alive[i] && alive[j]) Connect(i, j);
        }
    }
    for (i = 0; i < nm; i++) {
        if (!alive[i]) continue;
        Use(i);
        Session_EnterLobby();
        readyAt[i] = t_now + 150 + Rnd(100);
    }
    firstRound = (unsigned short)!wrapped;
    posSent = 0;

    limit = 1000 + MATCH_LIMIT;
    memset(startedAt, 0, sizeof(startedAt));
    memset(countFrom, 0, sizeof(countFrom));
    memset(prevPhase, 0, sizeof(prevPhase));
    clean = late < 0 && leaver < 0 && partAt == NEVER;
    for (i = 0; i < nm; i++) {
        if (failAt[i] != NEVER) clean = 0;
    }
    agreeRound = 0;
    for (; t_now < limit; t_now++) {
        int trouble = t_now == partAt || t_now == healAt ||
                      (back >= 0 && t_now == backAt);

        for (i = 0; i < nm; i++) {
            if ((!alive[i] && joinAt[i] == t_now) ||
                (alive[i] && failAt[i] == t_now))
                trouble = 1;
            if (!alive[i] && joinAt[i] == t_now) Join(i);
            if (alive[i] && failAt[i] == t_now) {
                if (cores[i].phase >= PHASE_WAIT) {
                    tCrash++;
                    if (failSilent[i]) tSilent++;
                    Use(i);
                    if (Session_IsReferee()) tTakeover++;
                }
                Crash(i);
            }
        }
        if (t_now == partAt) Partition();
        if (t_now == healAt) Heal();
        if (back >= 0 && t_now == backAt && !alive[back]) Restart(back);
        if (leaver >= 0 && t_now >= leaveAt && alive[leaver]) {
            Use(leaver);
            if (gC->phase >= PHASE_WAIT) {
                /* Esc to the lobby, or out to the menu */
                if (Rnd(3) && !IsServer(leaver)) Session_LeaveMatch();
                else Session_Quit();
                tLeave++;
                leaver = -1;
                trouble = 1;
            }
        }
        for (i = 0; i < nm; i++) {
            if (!alive[i] || readyAt[i] != t_now || IsServer(i)) continue;
            Use(i);
            gC->ready = 1;
            Session_Changed();
        }
        Deliver();
        for (i = 0; i < nm; i++) {
            if (!alive[i] || (t_now + i) % period[i]) continue;
            Use(i);
            /* one match only: nobody readies up again afterwards */
            Session_Tick(t_now + offset[i], (short)period[i]);
            if (tracing) {
                static int was[MAXM];
                int is = gC->phase + 10 * gC->watching + 100 * gC->round +
                         100000 * gC->nOrder + 1000000 * gC->refIdx;
                if (was[i] != is) {
                    was[i] = is;
                    printf("  t=%ld m%d phase %d round %u n %d ref %d watch %d "
                           "ready %d links %d%d%d%d\n", t_now, i, gC->phase,
                           gC->round, gC->nOrder, gC->refIdx, gC->watching,
                           gC->ready, linked[i][0], linked[i][1], linked[i][2],
                           linked[i][3]);
                }
            }
            if (!gC->autopilot && Rnd(8) == 0) {
                int k = Rnd(2);
                gC->inDx[k] = (signed char)(Rnd(3) - 1);
                gC->inDy[k] = (signed char)(Rnd(3) - 1);
                gC->inBomb[k] = (unsigned char)(Rnd(10) == 0);
            }
            /* press Enter now and then on the score screens */
            if ((gC->phase == PHASE_SCORE || gC->phase == PHASE_MATCH) &&
                Rnd(200) == 0 && !IsServer(i)) {
                int last = gC->phase == PHASE_SCORE && gC->matchOver;

                Session_Continue();
                if (last && gC->phase == PHASE_MATCH) tSkipped++;
            }
            if (digesting) AddMachine();
            gC->events = 0;
            if (gC->phase >= PHASE_WAIT) {
                tOver += wrapped && gC->now < 0 && gC->round < 100;
                started = 1;
                if (!firstRound) firstRound = gC->round;
            }
            Counting(i);
            Record(i);
            Warned(i);
            if (partitioned || back >= 0) Invariants();
            if (i == late && gC->watching && !lateWatched) {
                lateWatched = 1;
                tWatched++;
            }
            if (i == late && gC->phase >= PHASE_WAIT && !gC->watching)
                latePlayed = 1;
        }
        if ((t_now & 3) == 0 || trouble) CheckAgreement(trouble);
        if (regroup && started && !seated) {
            /* once every machine has the new roster */
            for (i = 0; i < nm; i++) {
                if (alive[i] && cores[i].phase < PHASE_PLAY) break;
            }
            if (i == nm) {
                seated = 1;
                CheckSeats();
            }
        }
        if (started && (t_now & 63) == 0 && Finished()) {
            if (regroup || !(partitioned || back >= 0 || leaver >= 0)) break;
            Compare();
            memset(startedAt, 0, sizeof(startedAt));
            regroup = 1;
            started = 0;
            back = -1;
            limit = t_now + MATCH_LIMIT;
            Regroup();
        }
    }
    tMatches++;
    tLatePlayed += latePlayed;
    CHECK(started, "match started");
    tStill += !posSent;
    if (regroup && !seated && t_now < limit) {
        g_fails++;
        printf("  FAIL: seed %lu regroup:", seed);
        for (i = 0; i < nm; i++)
            printf(" [alive %d phase %d round %u ref %d watch %d n %d ready %d]",
                   alive[i], cores[i].phase, cores[i].round, cores[i].refIdx,
                   cores[i].watching, cores[i].nOrder, cores[i].ready);
        printf(" part %d back %d late %d\n", partitioned, back, late);
    }
    if (t_now >= limit) {
        g_fails++;
        printf("  FAIL: seed %lu did not finish:", seed);
        for (i = 0; i < nm; i++)
            printf(" [alive %d phase %d round %u ref %d watch %d]", alive[i],
                   cores[i].phase, cores[i].round, cores[i].refIdx,
                   cores[i].watching);
        printf("\n");
    }
    Compare();
    if (clean) CheckStarts();
}

/* ---- Fuzz ---- */

static void Invariants(void)
{
    int i, live = 0, grid = 0, r, c;

    CHECK(gC->phase <= PHASE_MATCH, "phase");
    CHECK(Session_Countdown() >= 0 && Session_Countdown() <= 3, "countdown");
    CHECK(gC->mMap < MAP_COUNT && gC->mMapSet <= MAP_ALL, "map id");
    CHECK(gC->matchRound == 0 ||
          gC->mMap == (gC->mMapSet == MAP_ALL
                           ? (gC->matchRound - 1) % MAP_COUNT
                           : gC->mMapSet), "the maps' turn");
    CHECK(gC->nOrder <= MAX_PLAYERS + gC->noSeatRef &&
          gC->refIdx <= gC->nOrder, "referee");
    CHECK(gC->closed >= 0 && gC->closed <= Map_CloseCount(), "closed");
    CHECK(gC->winner < MAX_PLAYERS || gC->winner == WINNER_DRAW, "winner");
    for (i = 0; i < MAX_PLAYERS; i++) {
        const Actor *a = &gC->a[i];
        CHECK(a->x >= 0 && a->x <= (MAP_COLS - 1) * UNIT &&
              a->y >= 0 && a->y <= (MAP_ROWS - 1) * UNIT, "actor on map");
        CHECK(a->kind <= KIND_BOT && a->range <= RANGE_MAX &&
              a->bombsMax <= BOMBS_MAX && a->speed <= SPEED_MAX &&
              a->pierce <= 1 && a->kick <= 1 && a->safeT >= 0 &&
              a->safeT <= SHIELD_SAFE_TICKS, "actor");
    }
    for (i = 0; i < MAX_BOMBS; i++) {
        const CBomb *b = &gC->bombs[i];
        if (!b->on) continue;
        live++;
        CHECK(b->col < MAP_COLS && b->row < MAP_ROWS, "bomb on map");
        CHECK(gC->bombGrid[b->row][b->col], "bomb where the grid says");
    }
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) grid += gC->bombGrid[r][c];
    }
    CHECK_EQ(grid, live, "bomb grid matches bombs");
}

static void Fuzz(long count, unsigned long seed)
{
    static Packet seen[64];
    int nseen = 0, i, k;
    long n;

    simRng = seed;
    nm = 3;
    for (n = 0; n < count; n++) {
        unsigned char *buf;
        unsigned char type;
        unsigned long ip;
        int len, src;

        if (n % 3000 == 0) {
            /* three fresh machines, played into a match */
            memset(cores, 0, sizeof(cores));
            memset(linked, 0, sizeof(linked));
            memset(lastTcp, 0, sizeof(lastTcp));
            nq = 0;
            t_now = 1000;
            latency = 1;
            jitter = lossPct = 0;
            for (i = 0; i < nm; i++) {
                alive[i] = 1;
                offset[i] = 0;
                Use(i);
                Session_Init(Ip(i), "f", i, (unsigned long)n + i);
                gC->autopilot = 1;
                gC->bots = 1;
            }
            Connect(0, 1);
            Connect(0, 2);
            Connect(1, 2);
            for (i = 0; i < nm; i++) {
                Use(i);
                Session_EnterLobby();
                gC->ready = (unsigned char)(n % 9000 != 6000);
                Session_Changed();
            }
        }
        t_now++;
        /* remember real traffic to damage later */
        for (k = 0; k < nq; k++) {
            if (!queue[k].kind && Rnd(8) == 0) {
                if (nseen < 64) seen[nseen++] = queue[k];
                else seen[Rnd(64)] = queue[k];
            }
        }
        Deliver();
        for (i = 0; i < nm; i++) {
            Use(i);
            Session_Tick(t_now, 1);
            gC->events = 0;
        }

        src = Rnd(nm);
        ip = Rnd(10) ? Ip(src) : (unsigned long)Rnd(3) * 0x0A000009UL;
        if (nseen && Rnd(4)) {
            const Packet *p = &seen[Rnd(nseen)];
            type = p->type;
            len = p->len;
            if (Rnd(5) == 0) len = Rnd(len + 1);
            if (Rnd(20) == 0) len = Rnd(MSG_MAXLEN + 1);
            buf = (unsigned char *)malloc(len ? (size_t)len : 1);
            for (k = 0; k < len; k++)
                buf[k] = k < p->len ? p->data[k] : (unsigned char)Rnd(256);
            for (k = Rnd(4); k > 0 && len; k--)
                buf[Rnd(len)] = (unsigned char)(Rnd(2) ? Rnd(256) : Rnd(16));
        } else {
            type = (unsigned char)(Rnd(4) ? MSG_FIRST + Rnd(MSG_LAST -
                                   MSG_FIRST + 1) : Rnd(256));
            len = Rnd(2) ? Rnd(60) : Rnd(MSG_MAXLEN + 1);
            buf = (unsigned char *)malloc(len ? (size_t)len : 1);
            for (k = 0; k < len; k++)
                buf[k] = (unsigned char)(Rnd(2) ? Rnd(256) : Rnd(16));
        }
        Use((src + 1 + Rnd(nm - 1)) % nm);
        /* half the time it carries the current round, to get past that test */
        if (len >= 2 && type > MSG_START && Rnd(2)) {
            buf[0] = (unsigned char)(gC->round >> 8);
            buf[1] = (unsigned char)gC->round;
        }
        Session_Message(ip, type, buf, len, t_now);
        free(buf);
        Session_Tick(t_now, 1);
        gC->events = 0;
        if (n % 16 == 0 || Rnd(8) == 0) Invariants();
        if (g_fails > 20) return;
    }
    printf("  %ld fuzzed messages\n", count);
}

/* The retry rule net.c follows. */
static void TestDiscoveryRetry(void)
{
    static Core c;
    Core *was = gC;

    gC = &c;
    Session_Init(0x0A000002UL, "n", 1, 1);
    Session_NetStarted(1, 100);
    CHECK(!gC->netPending && !Session_NetRetryDue(10000), "up: no retry");
    Session_NetStarted(0, 100);
    CHECK(gC->netPending && !Session_NetRetryDue(100 + NET_RETRY_TICKS - 1),
          "waits before retrying");
    CHECK(Session_NetRetryDue(100 + NET_RETRY_TICKS), "retries when due");
    gC->phase = PHASE_PLAY;
    CHECK(!Session_NetRetryDue(100000), "never under a match");
    gC->phase = PHASE_LOBBY;
    Session_PeerUp(0x0A000003UL, "m", 200);
    CHECK(!Session_NetRetryDue(100000), "never while connected");
    Session_PeerDown(0x0A000003UL);
    CHECK(Session_NetRetryDue(100000), "again once alone");
    Session_NetStarted(1, 1000);
    CHECK(!gC->netPending, "cleared once it works");
    gC = was;
}

static void Lobby(unsigned long from, unsigned long you)
{
    unsigned char m[LOBBY_LEN];

    memset(m, 0, sizeof(m));
    m[0] = BT_PROTOCOL_VERSION;
    m[3] = 1;
    NetWire_PutU32(m + 10, you);
    Session_Message(from, MSG_LOBBY, m, sizeof(m), 200);
}

/* A machine that has its own address wrong goes by the one others see, and
 * does not waver when two of them see different ones. */
static void TestOwnAddress(void)
{
    static Core c;
    Core *was = gC;

    gC = &c;
    Session_Init(0x0A000002UL, "n", 1, 1);
    Session_EnterLobby();
    Session_PeerUp(0x0B000003UL, "a", 200);
    Session_PeerUp(0x0B000004UL, "b", 200);
    Lobby(0x0B000003UL, 0x0B000009UL);
    CHECK(gC->myIp == 0x0B000009UL, "takes the address others see");
    Lobby(0x0B000004UL, 0x0C000009UL);
    CHECK(gC->myIp == 0x0B000009UL, "keeps it while one of them uses it");
    Lobby(0x0B000003UL, 0x0B000004UL);
    CHECK(gC->myIp == 0x0B000009UL, "never another machine's");
    gC = was;
}

/* m1 has all but given m2 up (its LOBBYs were lost) when m0's START comes:
 * the five seconds must start again, or the live referee is dropped at once. */
static void TestQuietAtStart(void)
{
    int i, k, after = 0;

    memset(cores, 0, sizeof(cores));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    nm = 3;
    nq = 0;
    t_now = 1000;
    latency = 1;
    jitter = lossPct = 0;
    for (i = 0; i < nm; i++) {
        alive[i] = 1;
        offset[i] = 0;
        Use(i);
        Session_Init(Ip(i), "n", i == 2 ? 3 : 1, 7);
    }
    Connect(0, 1);
    Connect(0, 2);
    Connect(1, 2);
    for (i = 0; i < nm; i++) {
        Use(i);
        Session_EnterLobby();
        gC->ready = 1;
        Session_Changed();
    }
    while (after < 10 && t_now < 3000) {
        t_now++;
        for (k = 0; k < nq; k++) {
            if (queue[k].src == 2 && queue[k].dst == 1)
                queue[k--] = queue[--nq];
        }
        Use(1);
        for (k = 0; k < MAX_PEERS; k++) {
            if (gC->phase == PHASE_LOBBY && gC->peers[k].ip == Ip(2))
                gC->peers[k].lastHeard = t_now - LIVENESS_TICKS + 2;
        }
        Deliver();
        for (i = 0; i < nm; i++) {
            Use(i);
            Session_Tick(t_now, 1);
        }
        if (cores[1].phase == PHASE_WAIT) after++;
    }
    CHECK_EQ(after, 10, "the round started");
    CHECK_EQ(cores[1].refIdx, 0, "the quiet member is still the referee");
}

/* The referee repeats SYNC: a second copy must change nothing at all, so
 * nothing is redrawn for it. */
static void TestIdenticalSync(void)
{
    static Core once;
    unsigned long referee;
    int k;

    while (cores[1].phase != PHASE_PLAY && t_now < 3000) {
        t_now++;
        Deliver();
        for (k = 0; k < nm; k++) {
            Use(k);
            Session_Tick(t_now, 1);
        }
    }
    CHECK_EQ(cores[1].phase, PHASE_PLAY, "in play");
    nq = 0;
    referee = cores[1].order[cores[1].refIdx];
    CHECK(referee == Ip(2), "the fastest");
    Use(2);
    CHECK(Session_IsReferee(), "it knows");
    Session_SendSync(Ip(1));
    CHECK(nq == 1 && queue[0].type == MSG_SYNC, "a SYNC");
    Use(1);
    for (k = 0; k < 2; k++) {
        memcpy(&once, gC, sizeof(once));
        Session_Message(referee, MSG_SYNC, queue[0].data, queue[0].len, t_now);
    }
    CHECK(!memcmp(&once, gC, sizeof(once)), "the second SYNC changes nothing");
    nq = 0;
}

/* What the lobby shows is what START gives, whatever colours were picked. */
static void LobbySeats(unsigned long seed)
{
    Seat shown[MAXM][MAX_PLAYERS];
    int i, k, waiting;

    memset(cores, 0, sizeof(cores));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    simRng = seed * 2654435761UL + 1;
    nm = 2 + Rnd(3);
    nq = 0;
    t_now = 1000;
    latency = 1;
    jitter = lossPct = 0;
    for (i = 0; i < nm; i++) {
        alive[i] = 1;
        offset[i] = 0;
        Use(i);
        Session_Init(Ip(i), "n", 1 + Rnd(3), seed);
        gC->colour = (unsigned char)Rnd(2);
        gC->nlocal = (unsigned char)(Rnd(3) == 0 ? 2 : 1);
        gC->bots = (unsigned char)Rnd(4);
    }
    for (i = 0; i < nm; i++) {
        for (k = i + 1; k < nm; k++) Connect(i, k);
    }
    for (i = 0; i < nm; i++) {
        Use(i);
        Session_EnterLobby();
    }
    for (waiting = 1; waiting && t_now < 2000; t_now++) {
        if (t_now == 1200) {
            for (i = 0; i < nm; i++) {
                Use(i);
                Session_LobbySeats(shown[i]);
                gC->ready = 1;
                Session_Changed();
            }
        }
        Deliver();
        waiting = 0;
        for (i = 0; i < nm; i++) {
            Use(i);
            Session_Tick(t_now, 1);
            if (gC->phase < PHASE_WAIT) waiting = 1;
        }
    }
    CHECK(!waiting, "lobby seats: the match started");
    for (i = 0; i < nm; i++) {
        for (k = 0; k < MAX_PLAYERS; k++) {
            const Actor *a = &cores[i].a[k];
            const Seat *s = &shown[i][k];
            CHECK(s->kind == a->kind &&
                  (a->kind == KIND_NONE ||
                   (s->colour == a->colour && s->ip == a->ip &&
                    s->localIdx == a->localIdx)),
                  "the lobby showed the seat START gave");
        }
    }
    nq = 0;
}

static void TestLobbySeats(void)
{
    unsigned long seed;

    for (seed = 1; seed <= TIMES(200); seed++) LobbySeats(seed);
}

static int BotSeats(void)
{
    Seat seats[MAX_PLAYERS];
    int k, n = 0;

    Session_LobbySeats(seats);
    for (k = 0; k < MAX_PLAYERS; k++) n += seats[k].kind == KIND_BOT;
    return n;
}

/* A machine that comes back while the others play waits in the lobby, and
 * must not be promised robots that will never sit down there. */
static void TestNoBotsWhileWaiting(void)
{
    int k, others = 0;

    LobbySeats(1);
    Use(0);
    Session_EnterLobby();
    gC->bots = 3;
    gC->nlocal = 1;
    for (k = 0; k < MAX_PEERS; k++) {
        if (gC->peers[k].used && others++) gC->peers[k].used = 0;
        gC->peers[k].bots = 3;
        gC->peers[k].phase = PHASE_LOBBY;
    }
    CHECK(!Session_MatchElsewhere() && BotSeats() > 0, "robots in a free lobby");
    for (k = 0; k < MAX_PEERS; k++) gC->peers[k].phase = PHASE_PLAY;
    CHECK(Session_MatchElsewhere(), "the others are playing");
    CHECK_EQ(BotSeats(), 0, "no robots shown while waiting");
    nq = 0;
}

static int Seated_(void)
{
    int k, n = 0;

    for (k = 0; k < MAX_PLAYERS; k++) n += gC->a[k].kind == KIND_HUMAN;
    return n;
}

static void Frames(long until, const int *dir);

static int AllIn(int phase)
{
    int i;

    for (i = 0; i < nm; i++) {
        if (cores[i].phase != phase) return 0;
    }
    return 1;
}

static void ReadyUp(int i)
{
    Use(i);
    gC->ready = 1;
    Session_Changed();
}

/* A rematch asked for while one machine is still on the winner's card waits
 * for it; the card times out, so the wait ends. */
static void TestRematchWaits(void)
{
    int i;
    long end;

    memset(cores, 0, sizeof(cores));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    simRng = 77;
    nm = 3;
    nq = 0;
    t_now = 1000;
    latency = 1;
    jitter = lossPct = 0;
    for (i = 0; i < nm; i++) {
        alive[i] = 1;
        offset[i] = 0;
        period[i] = 2;
        Use(i);
        Session_Init(Ip(i), "n", 2, 5);
        gC->bots = 0;
        gC->bestOf = 1;
        gC->autopilot = 1;
    }
    Connect(0, 1);
    Connect(0, 2);
    Connect(1, 2);
    for (i = 0; i < nm; i++) {
        Use(i);
        Session_EnterLobby();
    }
    Frames(t_now + 100, 0);
    for (i = 0; i < nm; i++) ReadyUp(i);
    for (end = t_now + MATCH_LIMIT; !AllIn(PHASE_MATCH) && t_now < end; )
        Frames(t_now + 2, 0);
    CHECK(AllIn(PHASE_MATCH), "all on the winner's card");
    for (i = 0; i < 2; i++) {
        Use(i);
        Session_Continue();
    }
    Frames(t_now + 20, 0);
    ReadyUp(0);
    ReadyUp(1);
    Frames(t_now + 4 * START_SETTLE_TICKS, 0);
    CHECK(cores[2].phase == PHASE_MATCH, "the third is still on the card");
    CHECK(cores[0].phase == PHASE_LOBBY && cores[1].phase == PHASE_LOBBY,
          "no rematch without it");
    Use(0);
    CHECK(Session_AtCard(), "and they are told why");
    Frames(t_now + MATCH_TICKS, 0);
    CHECK(cores[2].phase == PHASE_LOBBY, "the card times out");
    Use(0);
    CHECK(!Session_AtCard(), "nobody on a card now");
    ReadyUp(2);
    Frames(t_now + 4 * START_SETTLE_TICKS, 0);
    for (i = 0; i < nm; i++) {
        Use(i);
        CHECK(gC->phase >= PHASE_WAIT && Seated_() == 3,
              "the rematch has everyone");
    }
    /* one walks out: the others are told it left, not that it died */
    Use(2);
    Session_LeaveMatch();
    Frames(t_now + 40, 0);
    Use(0);
    for (i = 0; i < MAX_PLAYERS; i++) {
        CHECK(Session_SlotLeft(i) ==
              (gC->a[i].kind == KIND_HUMAN && gC->a[i].ip == Ip(2)),
              "its robot is marked as gone");
    }
    CHECK(Session_SeatFree(), "and its seat is free");
    nq = 0;
}

/* One machine at 3 frames a second (a Mac SE, busy) and two at 30, each
 * player holding a direction on a board without crates: all go as far, and
 * all agree where everyone is. */
static void Frames(long until, const int *dir)
{
    int i, s;

    for (; t_now < until; ) {
        t_now++;
        Deliver();
        for (i = 0; i < nm; i++) {
            if (!alive[i] || t_now % period[i]) continue;
            Use(i);
            gC->inDx[0] = 0;
            for (s = 0; dir && s < MAX_PLAYERS; s++) {
                if (gC->a[s].ip == Ip(i)) gC->inDx[0] = (signed char)dir[s];
            }
            Session_Tick(t_now, (short)period[i]);
        }
    }
}

static void TestSlowMachine(void)
{
    static const int kPeriod[3] = { 20, 2, 2 };
    int dir[MAX_PLAYERS], x0[MAX_PLAYERS];
    int i, s, r, c, went, moved = 0;

    memset(cores, 0, sizeof(cores));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    memset(alive, 0, sizeof(alive));
    nm = 3;
    nq = 0;
    t_now = 1000;
    latency = 2;
    jitter = lossPct = 0;
    for (i = 0; i < nm; i++) {
        alive[i] = 1;
        offset[i] = 0;
        period[i] = kPeriod[i];
        Use(i);
        Session_Init(Ip(i), "n", i ? 2 : 0, 99UL);
    }
    for (i = 0; i < nm; i++) {
        for (s = i + 1; s < nm; s++) Connect(i, s);
    }
    for (i = 0; i < nm; i++) {
        Use(i);
        Session_EnterLobby();
        gC->ready = 1;
        Session_Changed();
    }
    while ((cores[0].phase != PHASE_PLAY || cores[1].phase != PHASE_PLAY ||
            cores[2].phase != PHASE_PLAY) && t_now < 3000)
        Frames(t_now + 20, 0);
    CHECK_EQ(cores[0].phase, PHASE_PLAY, "slow machine in play");
    for (i = 0; i < nm; i++) {
        for (r = 0; r < MAP_ROWS; r++) {
            for (c = 0; c < MAP_COLS; c++) {
                if (cores[i].map.tiles[r][c] == TILE_BLOCK)
                    cores[i].map.tiles[r][c] = TILE_FLOOR;
            }
        }
    }
    /* and without the pickups under them: a speed-up would add distance */
    for (i = 0; i < nm; i++) memset(cores[i].taken, 0xFF, MASK_BYTES);
    Frames(t_now + 20 - t_now % 20, 0);
    for (s = 0; s < MAX_PLAYERS; s++) {
        x0[s] = cores[0].a[s].x;
        dir[s] = x0[s] < MAP_COLS * UNIT / 2 ? 1 : -1;
    }
    Frames(t_now + 100, dir);
    Frames(t_now + 100, 0);
    for (s = 0; s < MAX_PLAYERS; s++) {
        const Actor *a = &cores[0].a[s];

        if (a->kind == KIND_NONE) continue;
        for (i = 0; i < nm; i++) {
            CHECK(cores[i].a[s].x == a->x && cores[i].a[s].y == a->y &&
                  cores[i].a[s].alive, "all agree where a player is");
        }
        went = a->x > x0[s] ? a->x - x0[s] : x0[s] - a->x;
        CHECK_EQ(went, 100 * UNIT / 12, "as far as time allows");
        moved++;
    }
    CHECK_EQ(moved, 3, "three players");
    nq = 0;
}

/* A member that stops hearing the referee ends up in the lobby and knows
 * why. */
static void TestCutOff(void)
{
    int i, j;

    memset(cores, 0, sizeof(cores));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    memset(alive, 0, sizeof(alive));
    nm = 3;
    nq = 0;
    t_now = 1000;
    latency = 2;
    jitter = lossPct = 0;
    for (i = 0; i < nm; i++) {
        alive[i] = 1;
        offset[i] = 0;
        period[i] = 2;
        Use(i);
        Session_Init(Ip(i), "c", 2 - i, 99UL);
    }
    for (i = 0; i < nm; i++) {
        for (j = i + 1; j < nm; j++) Connect(i, j);
    }
    for (i = 0; i < nm; i++) {
        Use(i);
        Session_EnterLobby();
        gC->ready = 1;
        Session_Changed();
    }
    while (cores[2].phase != PHASE_PLAY && t_now < 3000)
        Frames(t_now + 20, 0);
    CHECK_EQ(cores[2].phase, PHASE_PLAY, "in play before the cut");
    /* nothing from the referee for as long as a match waits for it */
    Use(2);
    gC->refHeard = gC->now - STALL_TICKS;
    Session_Tick(gC->now, 1);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "the cut-off machine gave up");
    CHECK_EQ(gC->dropped, 1, "and knows why it is in the lobby");
    CHECK(!cores[0].dropped && !cores[1].dropped, "nobody else says so");
    nq = 0;
}

/* Messages and bytes to and from a slow Mac in a round. */
static double Traffic(int from, int to, const char *what, long ticks)
{
    long msgs = 0, pos = nMsg[from][to][MSG_POS],
         lobby = nMsg[from][to][MSG_LOBBY];
    int t;

    for (t = 0; t <= MSG_LAST; t++) msgs += nMsg[from][to][t];
    if (what)
        printf("  %s a second: %.1f datagrams (%.1f POS, %.1f LOBBY), "
               "%.0f bytes\n", what, msgs * 60.0 / ticks, pos * 60.0 / ticks,
               lobby * 60.0 / ticks, nByte[from][to] * 60.0 / ticks);
    return msgs * 60.0 / ticks;
}

/* `n` machines into a round: the first is the referee, the last a slow Mac. */
static void StartRound(int n, int bots);

/* A member's clock comes to the referee's, and every machine sounds the
 * alarm, once. */
static void TestSuddenDeath(void)
{
    int i;

    StartRound(3, 0);
    period[2] = 2;
    cores[1].playStart += 300;
    Frames(t_now + 2 * SYNC_TICKS, 0);
    for (i = 1; i < nm; i++)
        CHECK(labs((t_now - cores[i].playStart) -
                   (t_now - cores[0].playStart)) <= 30,
              "one clock for the round");
    for (i = 0; i < nm; i++) {
        cores[i].playStart = t_now - SUDDEN_DEATH_TICKS + 60;
        cores[i].events = 0;
    }
    Frames(t_now + SYNC_TICKS, 0);
    for (i = 0; i < nm; i++) {
        CHECK(cores[i].events & (1 << EV_HURRY), "the alarm here too");
        cores[i].events = 0;
    }
    Frames(t_now + CLOSE_TICKS * 3, 0);
    for (i = 0; i < nm; i++)
        CHECK(!(cores[i].events & (1 << EV_HURRY)), "once");
    nq = 0;
}

static void StartRound(int n, int bots)
{
    int i, s, playing;

    memset(cores, 0, sizeof(cores));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    memset(alive, 0, sizeof(alive));
    memset(nMsg, 0, sizeof(nMsg));
    memset(nByte, 0, sizeof(nByte));
    nm = n;
    nq = 0;
    t_now = 1000;
    latency = 1;
    jitter = lossPct = 0;
    for (i = 0; i < nm; i++) {
        alive[i] = 1;
        offset[i] = 0;
        period[i] = i == nm - 1 ? 22 : 2;
        Use(i);
        Session_Init(Ip(i), "n", i < nm - 1 ? 2 : 0, 99UL);
    }
    for (i = 0; i < nm; i++) {
        for (s = i + 1; s < nm; s++) Connect(i, s);
    }
    for (i = 0; i < nm; i++) {
        Use(i);
        Session_EnterLobby();
        gC->bots = (unsigned char)bots;
        gC->ready = 1;
        Session_Changed();
    }
    do {
        Frames(t_now + 1, 0);
        for (i = 0, playing = 0; i < nm; i++)
            playing += cores[i].phase == PHASE_PLAY;
    } while (playing < nm && t_now < 3000);
    CHECK_EQ(playing, nm, "everyone in play");
}

/* Everyone walks to and fro on an empty board; nobody lays bombs. */
static void Stroll(long ticks)
{
    int dir[MAX_PLAYERS];
    long until = t_now + ticks;
    int i, s;

    while (t_now < until) {
        for (s = 0; s < MAX_PLAYERS; s++) dir[s] = t_now / 88 % 2 ? -1 : 1;
        for (i = 0; i < nm; i++) {
            Use(i);
            memset(gC->bombs, 0, sizeof(gC->bombs));
            gC->liveOk = 0;
        }
        Frames(t_now + 1, dir);
    }
}

/* What a slow Mac has to take in and send with a fast referee that has a
 * bot, another fast Mac, and everyone on the move. Each datagram costs it
 * 15 ms in and 10 ms out. */
static void TestTraffic(void)
{
    double in, out;

    StartRound(3, 1);
    counting = 1;
    Stroll(3600);
    counting = 0;
    CHECK_EQ(cores[2].phase, PHASE_PLAY, "still in play");
    in = Traffic(0, 2, "referee to slow", 3600) +
         Traffic(1, 2, "fast to slow", 3600);
    out = Traffic(2, 0, "slow to referee", 3600) +
          Traffic(2, 1, "slow to fast", 3600);
    Traffic(0, 1, "referee to fast", 3600);
    Traffic(1, 0, "fast to referee", 3600);
    CHECK(in <= 8.0, "few datagrams into a slow Mac");
    CHECK(out <= 4.0, "few datagrams out of a slow Mac");
    nq = 0;
}

/* All of a machine's traffic, from the others or to them (tests/budget.txt). */
static void Whole(int m, int out, const char *what, long ticks)
{
    long msgs = 0, bytes = 0;
    int i, t;

    for (i = 0; i < nm; i++) {
        int from = out ? m : i, to = out ? i : m;

        if (i == m) continue;
        for (t = 0; t <= MSG_LAST; t++) msgs += nMsg[from][to][t];
        bytes += nByte[from][to];
    }
    printf("traffic: datagrams a second, %s: %ld\n", what,
           (msgs * 60 + ticks - 1) / ticks);
    printf("traffic: bytes a second, %s: %ld\n", what,
           (bytes * 60 + ticks - 1) / ticks);
}

/* Four people, each at his own computer, one of them a Mac SE. */
static void TestTrafficFour(void)
{
    StartRound(4, 0);
    counting = 1;
    Stroll(3600);
    counting = 0;
    CHECK_EQ(cores[3].phase, PHASE_PLAY, "still in play");
    Whole(3, 0, "into an SE", 3600);
    Whole(3, 1, "out of an SE", 3600);
    Whole(0, 0, "into the referee", 3600);
    Whole(0, 1, "out of the referee", 3600);
    nq = 0;
}

/* A slow Mac that turns up during a round and only watches it. */
static void TestTrafficWatching(void)
{
    double in, out;
    int i;

    StartRound(3, 1);
    alive[3] = 1;
    offset[3] = 0;
    period[3] = 22;
    nm = 4;
    Use(3);
    Session_Init(Ip(3), "n", 0, 99UL);
    for (i = 0; i < 3; i++) Connect(i, 3);
    Use(3);
    Session_EnterLobby();
    gC->ready = 1;
    Session_Changed();
    Stroll(600);
    CHECK(cores[3].watching, "watches");
    memset(nMsg, 0, sizeof(nMsg));
    memset(nByte, 0, sizeof(nByte));
    counting = 1;
    Stroll(3000);
    counting = 0;
    in = Traffic(0, 3, "referee to watcher", 3000) +
         Traffic(1, 3, "fast to watcher", 3000) +
         Traffic(2, 3, "slow to watcher", 3000);
    out = Traffic(3, 0, "watcher to referee", 3000) +
          Traffic(3, 1, "watcher to fast", 3000) +
          Traffic(3, 2, "watcher to slow", 3000);
    CHECK(in <= 9.0, "few datagrams into a slow watcher");
    CHECK(out <= 2.5, "few datagrams out of a slow watcher");
    for (i = 0; i < 3; i++) {
        CHECK_EQ(cores[i].phase, PHASE_PLAY, "the round goes on");
    }
    CHECK(cores[3].watching, "still watching");
    nq = 0;
}

static int SlotOf(int machine)
{
    int s;

    for (s = 0; s < MAX_PLAYERS; s++) {
        if (cores[0].a[s].kind == KIND_HUMAN && cores[0].a[s].ip == Ip(machine))
            return s;
    }
    CHECK(0, "a seat");
    return 0;
}

static void Place(int machine, int slot, int col, int row)
{
    Actor *a = &cores[machine].a[slot];

    a->x = a->tx = (short)(col * UNIT);
    a->y = a->ty = (short)(row * UNIT);
}

/* A flame at (1,1): does the slow Mac's player die, when it really is at
 * (ownCol, 1) and the others believe it at (seenCol, 1)? */
static void SlowVictim(int ownCol, int seenCol, int dies)
{
    static const unsigned char kNone[4] = { 0, 0, 0, 0 };
    int i, s;

    StartRound(3, 0);
    s = SlotOf(2);
    for (i = 0; i < nm; i++) Place(i, s, i == 2 ? ownCol : seenCol, 1);
    for (i = 0; i < nm; i++) {
        Use(i);
        Round_Blast(0, 1, 1, 0, kNone);
    }
    Frames(t_now + 60, 0);
    for (i = 0; i < nm; i++)
        CHECK_EQ(!cores[i].a[s].alive, dies, "the victim's machine decides");
    nq = 0;
}

/* The slow Mac's news goes round by the referee; when that dies the others
 * talk to each other again. */
static void TestRelayFailover(void)
{
    int i, s, m;

    StartRound(4, 0);
    for (i = 0; i < nm; i++) {
        memset(cores[i].taken, 0xFF, MASK_BYTES);
    }
    Stroll(600);
    counting = 1;
    Stroll(600);
    counting = 0;
    CHECK_EQ((int)nMsg[3][1][MSG_POS], 0, "slow sends by the referee");
    CHECK_EQ((int)nMsg[1][3][MSG_POS], 0, "and is told by the referee");
    CHECK(nMsg[1][2][MSG_POS] > 30, "fast to fast stays direct");
    alive[0] = 0;
    period[0] = 1000000000;   /* and stops ticking */
    Stroll(900);
    Frames(t_now + 100, 0);
    CHECK(cores[1].refIdx == 1 && cores[2].refIdx == 1 &&
          cores[3].refIdx == 1, "the next in line is referee");
    for (m = 1; m < nm; m++) {
        s = SlotOf(m);
        for (i = 1; i < nm; i++)
            CHECK(cores[i].a[s].x == cores[m].a[s].x &&
                  cores[i].a[s].y == cores[m].a[s].y && cores[i].a[s].alive,
                  "all agree where a player is after the takeover");
    }
    nq = 0;
}

/* Three machines in the lobby, all ready, the last of another version. */
static void MixedLobby(void)
{
    int i, j;

    memset(cores, 0, sizeof(cores));
    memset(linked, 0, sizeof(linked));
    memset(lastTcp, 0, sizeof(lastTcp));
    nm = 3;
    nq = 0;
    t_now = 1000;
    latency = 1;
    jitter = lossPct = 0;
    otherVersion = 2;
    for (i = 0; i < nm; i++) {
        alive[i] = 1;
        offset[i] = 0;
        period[i] = 2;
        Use(i);
        Session_Init(Ip(i), "v", i, 99UL);  /* the odd one is the fastest */
    }
    for (i = 0; i < nm; i++) {
        for (j = i + 1; j < nm; j++) Connect(i, j);
    }
    for (i = 0; i < nm; i++) {
        Use(i);
        Session_EnterLobby();
        gC->bots = 0;
        gC->ready = 1;
        Session_Changed();
    }
}

/* It is kept out of the match, which starts without it, and plays a bot. Every
 * lobby says why. */
static void TestOtherVersion(void)
{
    int i, s;

    MixedLobby();
    Frames(t_now + 100, 0);
    for (i = 0; i < nm; i++) {
        Use(i);
        CHECK(Session_OtherVersion(), "the lobby knows of the other version");
    }
    while ((cores[0].phase != PHASE_PLAY || cores[1].phase != PHASE_PLAY) &&
           t_now < 3000)
        Frames(t_now + 20, 0);
    CHECK_EQ(cores[0].phase, PHASE_PLAY, "the match starts without it");
    CHECK_EQ(cores[1].phase, PHASE_PLAY, "for both of the same version");
    for (s = 0; s < MAX_PLAYERS; s++) {
        CHECK(cores[0].a[s].kind == KIND_NONE || cores[0].a[s].ip != Ip(2),
              "it has no seat");
        CHECK_EQ(cores[0].a[s].kind, cores[1].a[s].kind, "seats agree");
        CHECK(cores[2].a[s].kind != KIND_HUMAN || cores[2].a[s].ip == Ip(2),
              "nor have they one in its own match");
    }
    CHECK_EQ(SlotOf(0) >= 0 && SlotOf(1) >= 0, 1, "both have a seat");
    Crash(2);
    Frames(t_now + 200, 0);
    Use(0);
    CHECK(!Session_OtherVersion(), "and is forgotten once it has gone");
    CHECK_EQ(gC->phase, PHASE_PLAY, "which disturbs nobody");
    otherVersion = -1;
    nq = 0;
}

/* A machine walks out, comes back for the next match, and only then the word
 * that it left arrives: that was about the round before. */
static void TestLateLeave(void)
{
    static Packet held[MAXM];
    int i, k, n = 0;
    unsigned short before;

    StartRound(3, 0);
    before = cores[0].round;
    nq = 0;
    Use(2);
    Session_LeaveMatch();
    for (k = 0; k < nq; k++) {
        if (queue[k].type != MSG_LEAVE) continue;
        CHECK_EQ(NetWire_GetU16(queue[k].data), before, "LEAVE says which");
        held[n++] = queue[k];
        queue[k--] = queue[--nq];
    }
    CHECK_EQ(n, 2, "the others are told");
    for (i = 0; i < 2; i++) {
        Use(i);
        Session_LeaveMatch();
    }
    Frames(t_now + 60, 0);
    for (i = 0; i < nm; i++) {
        Use(i);
        CHECK_EQ(gC->phase, PHASE_LOBBY, "all in the lobby");
        gC->ready = 1;
        Session_Changed();
    }
    do Frames(t_now + 1, 0);
    while (cores[0].phase != PHASE_PLAY && t_now < 6000);
    CHECK(cores[0].round != before && SlotOf(2) >= 0, "back in a new match");
    for (k = 0; k < n; k++) {
        held[k].at = t_now;
        *Push() = held[k];
    }
    Frames(t_now + 20, 0);
    for (i = 0; i < 2; i++)
        CHECK(cores[i].a[SlotOf(2)].alive && !cores[i].a[SlotOf(2)].left,
              "a late LEAVE takes nobody out of a later round");
    /* the word about this round still counts */
    Use(2);
    Session_LeaveMatch();
    Frames(t_now + 20, 0);
    for (i = 0; i < 2; i++)
        CHECK(cores[i].a[SlotOf(2)].left, "a LEAVE of this round does");
    nq = 0;
}

/* One of four machines stops: the other three say that its player left, in
 * the round and on the card, not that it is out and a spark now. */
static void TestCrashSeen(void)
{
    int who, silent, i, s;

    for (who = 0; who < 4; who++) {
        for (silent = 0; silent < 2; silent++) {
            StartRound(4, 0);
            s = SlotOf(who);
            failSilent[who] = silent;
            Crash(who);
            Frames(t_now + LIVENESS_TICKS + CONVERGE_TICKS / 2, 0);
            for (i = 0; i < nm; i++) {
                if (i == who) continue;
                Use(i);
                CHECK(gC->phase == PHASE_PLAY || gC->phase == PHASE_SCORE,
                      "the others play on");
                CHECK(gC->a[s].left && !gC->a[s].alive, "everybody sees it gone");
                CHECK(!Spark_On(s), "and no spark of it");
            }
            failSilent[who] = 0;
            alive[who] = 1;
        }
    }
    nq = 0;
}

/* Seeds that once ended with machines apart or a live machine dropped. */
static void Regressions(void)
{
    static const unsigned long kSeeds[] = {
        518, 890, 1085, 6793, 22852, 9628, 40621,
        102033, 102251, 156241, 103172, 109412, 109425, 112864, 116969, 117655
    };
    int i;

    for (i = 0; i < (int)(sizeof(kSeeds) / sizeof(kSeeds[0])); i++)
        RunMatch(kSeeds[i]);
    /* one with every machine an SE: a new referee they had hardly heard,
     * the old one having passed their news on */
    i = slowOnly;
    slowOnly = 1;
    RunMatch(152150);
    slowOnly = i;
}

/* With the people all out, the robots' round ends soon, the same for all. */
static void TestNoHumanLeft(void)
{
    long end;
    int i, s;

    StartRound(2, 2);
    period[1] = 2;
    for (i = 0; i < nm; i++) {
        for (s = 0; s < MAX_PLAYERS; s++) {
            if (cores[i].a[s].kind == KIND_HUMAN) cores[i].a[s].alive = 0;
        }
    }
    end = t_now + 2000;
    while (cores[0].phase == PHASE_PLAY && t_now < end) Frames(t_now + 10, 0);
    CHECK(cores[0].phase != PHASE_PLAY, "over in half a minute");
    Frames(t_now + 20, 0);
    CHECK_EQ(cores[1].winner, cores[0].winner, "one result");
    nq = 0;
}

/* The clock as every machine has it, the furthest behind and ahead. */
static void Elapsed(long *low, long *high)
{
    int i;

    *low = *high = t_now - cores[0].playStart;
    for (i = 1; i < nm; i++) {
        long e = t_now - cores[i].playStart;

        if (e < *low) *low = e;
        if (e > *high) *high = e;
    }
}

/* The next player of a kind goes out, on every machine. */
static void PutOut(int kind)
{
    int i, s;

    for (s = 0; s < MAX_PLAYERS; s++) {
        if (cores[0].a[s].kind == kind && cores[0].a[s].alive) break;
    }
    CHECK(s < MAX_PLAYERS, "one to put out");
    for (i = 0; i < nm && s < MAX_PLAYERS; i++) cores[i].a[s].alive = 0;
}

/* A person out brings sudden death near for those still sitting, a second
 * nearer still, and its walls come faster; a bot out changes nothing. */
static void TestOutBringsDeath(void)
{
    long low, high;
    int closed, i;

    StartRound(2, 2);
    period[1] = 2;
    PutOut(KIND_BOT);
    Frames(t_now + 2 * SYNC_TICKS, 0);
    Elapsed(&low, &high);
    CHECK(high < 4 * SYNC_TICKS + 600, "a bot is not waiting");
    nq = 0;

    StartRound(3, 1);             /* three people and a bot */
    period[2] = 2;
    PutOut(KIND_HUMAN);
    Frames(t_now + 100, 0);
    Elapsed(&low, &high);
    CHECK(low >= SUDDEN_DEATH_TICKS - OUT_FIRST_TICKS - 30 &&
          high < SUDDEN_DEATH_TICKS - OUT_MORE_TICKS,
          "one out: sudden death is near, on every machine");
    PutOut(KIND_HUMAN);
    Frames(t_now + 100, 0);
    Elapsed(&low, &high);
    CHECK(low >= SUDDEN_DEATH_TICKS - OUT_MORE_TICKS - 30 &&
          high < SUDDEN_DEATH_TICKS, "two out: nearer");
    for (i = 0; i < nm * MAX_PLAYERS; i++) {    /* where nothing comes yet */
        Actor *a = &cores[i / MAX_PLAYERS].a[i % MAX_PLAYERS];

        a->x = a->tx = a->y = a->ty = 7 * UNIT;
        a->safeT = 30000;
    }
    Frames(t_now + OUT_MORE_TICKS, 0);
    closed = cores[0].closed;
    CHECK(closed > 0, "and then the walls close");
    Frames(t_now + 4 * CLOSE_TICKS, 0);
    CHECK(cores[0].closed - closed >= 3, "one after the other");
    nq = 0;
}

/* Two at the first corner as sudden death begins, with these counts.  The
 * winner, the same on both machines and said the same way. */
static int WallBoth(unsigned long seed, int knocks1, int crates0, int *why)
{
    int i, winner;

    StartRound(2, 0);
    period[1] = 2;
    for (i = 0; i < nm; i++) {
        Actor *a = &cores[i].a[i];    /* both to the first corner */
        a->x = a->tx = UNIT;
        a->y = a->ty = UNIT;
        cores[i].seed = seed;
        cores[i].knocks[1] = (unsigned char)knocks1;
        cores[i].crates[0] = (unsigned char)crates0;
    }
    Frames(t_now + 30, 0);
    for (i = 0; i < nm; i++)
        cores[i].playStart = t_now - SUDDEN_DEATH_TICKS;
    for (i = 0; i < nm; i++) cores[i].closeFrom = 0;
    Frames(t_now + ROUND_SETTLE_TICKS + 60, 0);
    CHECK(!cores[0].a[0].alive && !cores[0].a[1].alive, "both walled in");
    winner = cores[0].winner;
    CHECK_EQ(cores[1].winner, winner, "the same on both");
    Use(0);
    *why = Round_Why(winner);
    Use(1);
    CHECK_EQ(Round_Why(winner), *why, "and for the same reason");
    CHECK(memcmp(&cores[0].tally, &cores[1].tally, sizeof(Tally)) == 0,
          "both show the same tally");
    CHECK_EQ(cores[0].tally.why, *why, "the card says it");
    CHECK_EQ(cores[0].tally.matchCrates[0], crates0, "and counts the match");
    nq = 0;
    return winner;
}

/* A wall that takes the last two together: more knocked out wins, then more
 * crates, then lots. */
static void TestWalledTogether(void)
{
    int round, why, winner, won[2] = { 0, 0 };

    CHECK_EQ(WallBoth(1UL << 16, 1, 5, &why), 1, "more knocked out wins");
    CHECK_EQ(why, WHY_KNOCKS, "and says so");
    CHECK_EQ(WallBoth(1UL << 16, 0, 5, &why), 0, "then more crates");
    CHECK_EQ(why, WHY_CRATES, "and says so");
    for (round = 0; round < 16; round++) {
        winner = WallBoth((unsigned long)(round + 1) << 16, 0, 0, &why);
        CHECK(winner < 2, "else one of them wins");
        CHECK_EQ(why, WHY_LOT, "by lot");
        if (winner < 2) won[winner]++;
    }
    CHECK(won[0] && won[1], "by lot, not by seat");
}

/* A knockout is credited to whose flame it was, on every machine. */
static void TestKnockCredit(void)
{
    int i, col, row;

    StartRound(3, 0);
    period[2] = 2;
    col = cores[1].a[1].x / UNIT;
    row = cores[1].a[1].y / UNIT;
    cores[1].flameT[row][col] = FLAME_TICKS;
    cores[1].flameBy[row][col] = 0;
    cores[1].lit |= (unsigned short)(1 << row);
    Frames(t_now + 30, 0);
    for (i = 0; i < nm; i++) {
        CHECK(!cores[i].a[1].alive, "burnt");
        CHECK_EQ(cores[i].knocks[0], 1, "one to the one who lit it");
        CHECK_EQ(cores[i].knocks[1], 0, "none to the burnt");
    }
    nq = 0;
}

/* Three draw their places each round; two and four keep theirs. */
static void TestPlaces(void)
{
    int round, people, seen[2] = { 0, 0 };

    for (people = 3; people <= 4; people++) {
        StartRound(people, 0);
        Use(0);
        for (round = 1; round <= 64; round++) {
            const Actor *a = &gC->a[0], *b = &gC->a[1];

            gC->round = (unsigned short)round;
            Round_Setup();
            seen[people - 3] |= 1 << ((a->x > MAP_COLS * UNIT / 2) +
                                      2 * (a->y > MAP_ROWS * UNIT / 2));
            CHECK(a->x != b->x || a->y != b->y, "each a corner of their own");
        }
        nq = 0;
    }
    CHECK_EQ(seen[0], 15, "three: every corner in turn");
    CHECK_EQ(seen[1], 1, "four: as ever");
}

static void TestNewestKey(void)
{
    KeyOrder o = { 0, 0 };

    CHECK_EQ(NewestDir(&o, HELD_UP), HELD_UP, "one key");
    CHECK_EQ(NewestDir(&o, HELD_UP | HELD_RIGHT), HELD_RIGHT, "the newer");
    CHECK_EQ(NewestDir(&o, HELD_UP | HELD_RIGHT), HELD_RIGHT, "still");
    CHECK_EQ(NewestDir(&o, HELD_UP), HELD_UP, "back to the one held");
    CHECK_EQ(NewestDir(&o, HELD_UP | HELD_DOWN), HELD_DOWN, "newer again");
    CHECK_EQ(NewestDir(&o, HELD_LEFT | HELD_DOWN), HELD_LEFT, "rolled over");
    CHECK_EQ(NewestDir(&o, 0), 0, "none");
}

/* ---- The parts, which ctest runs side by side ---- */

static void Cases(void)
{
    TestDiscoveryRetry();
    TestOwnAddress();
    TestQuietAtStart();
    TestIdenticalSync();
    TestLobbySeats();
    TestNoBotsWhileWaiting();
    TestRematchWaits();
    TestSlowMachine();
    TestCutOff();
    TestOtherVersion();
    TestLateLeave();
    TestCrashSeen();
    TestSuddenDeath();
    TestNewestKey();
    TestNoHumanLeft();
    TestOutBringsDeath();
    TestWalledTogether();
    TestKnockCredit();
    TestPlaces();
    TestTraffic();
    TestTrafficFour();
    TestTrafficWatching();
    SlowVictim(3, 1, 0);    /* seen in the flame, really out of it */
    SlowVictim(1, 3, 1);    /* seen safe, really in it */
    TestRelayFailover();
}

/* Four robots of a level by themselves on one machine, for a round: how
 * they decide, with the time an SE has for it and a faster Mac. */
static void Robots(int level, int speedClass, int dt)
{
    memset(cores, 0, sizeof(cores));
    nm = 1;
    nq = 0;
    Use(0);
    Session_Init(Ip(0), "n", speedClass, 42UL + (unsigned long)level);
    Session_EnterLobby();
    gC->bots = 3;
    gC->botLevel = (unsigned char)level;
    gC->mapId = (unsigned char)level;
    gC->autopilot = gC->ready = 1;
    for (t_now = 1000; t_now < 30000 && gC->matchRound < 2; t_now += dt) {
        Session_Tick(t_now, (short)dt);
        AddMachine();
        gC->events = 0;
    }
    CHECK_EQ(gC->matchRound, 2, "a round is played");
}

/* Whole matches as they went when these numbers were written down. Another
 * number is a changed rule, robot or message: if it was meant, write down the
 * new one; if not, something has broken that no other test looks at. It is the
 * same on every processor, or two kinds of Mac would not agree. */
static void TestDigest(void)
{
    static const struct { unsigned long seed, digest; } kKnown[] = {
        { 24, 0x5C6C435FUL },       /* nobody leaves */
        { 12, 0x6CE80997UL },       /* the referee crashes */
        { 33, 0xF650234EUL },       /* one joins late; sudden death */
        { 46, 0xD5CCA566UL },       /* one walks out, a link is cut */
        { 3, 0x0935B58CUL }         /* one crashes and comes back */
    };
    static const unsigned long kRobots[6] = {
        0x9FADB6F0UL, 0x24469EFDUL, 0xAD5402E2UL,       /* easy to hard */
        0x2777BABEUL, 0x424AC9CCUL, 0x304DD715UL        /* on an SE */
    };
    int i;

    digesting = 1;
    for (i = 0; i < (int)(sizeof(kKnown) / sizeof(kKnown[0])); i++) {
        digest = 2166136261UL;
        RunMatch(kKnown[i].seed);
        if (digest != kKnown[i].digest)
            printf("  seed %lu: 0x%08lX\n", kKnown[i].seed, digest);
        CHECK(digest == kKnown[i].digest, "the match goes as it always went");
    }
    for (i = 0; i < 6; i++) {
        digest = 2166136261UL;
        Robots(i % 3, i < 3 ? 2 : 0, i < 3 ? 2 : 5 * i - 8);
        if (digest != kRobots[i])
            printf("  robots %d: 0x%08lX\n", i, digest);
        CHECK(digest == kRobots[i], "robots decide as they always did");
    }
    digesting = 0;
}

static void Matches(long first, long count)
{
    long i;

    for (i = 0; i < count && g_fails < 20; i++)
        RunMatch((unsigned long)(first + i));
}

/* The seeds that went wrong once, and a share of matches with a machine at
 * 2 to 3 frames a second in them. */
static void Known(void)
{
    int was = longFrames;

    Regressions();
    longFrames = 1;
    Matches(5000, 100);
    longFrames = was;
}

/* What the matches held: a scenario that never happens tests nothing. */
static void Totals(void)
{
    printf("  %ld matches, %ld rounds (%ld draws, %ld reached sudden death), "
           "%ld machine comparisons, %ld power-ups\n",
           tMatches, tRounds, tDraw, tSudden, tCompared, tPickups);
    printf("  %ld shields broken, %ld piercing players\n",
           tShield, tPierce);
    printf("  %ld crashes (%ld silent, %ld of the referee), %ld walk-outs, "
           "%ld late joins (%ld then played)\n",
           tCrash, tSilent, tTakeover, tLeave, tLate, tLatePlayed);
    printf("  %ld links cut (%ld healed), %ld machines came back\n",
           tPart, tHeal, tBack);
    printf("  %ld late joiners watched a round first\n", tWatched);
    printf("  %ld walls of sudden death marked before they landed\n", tWarned);
    printf("  %ld final score cards skipped\n", tSkipped);
    printf("  %ld counts run in full; %ld round starts compared, "
           "worst skew %ld ticks\n", tCounted, tStarts, worstSkew);
    printf("  %ld second matches with everyone left after trouble\n", tRegroup);
    printf("  agreed at %ld moments of play, longest apart %ld ticks\n",
           tAgreed, worstApart);
    if (tMatches < 100) return;
    CHECK(tStill * 10 <= tMatches, "who walks is seen to walk");
    if (wrapped && sizeof(long) == 4) CHECK(tOver > 0, "they did run over");
    if (served) CHECK(tServed > tRounds / 2, "the server refereed");
    CHECK(tWarned > 0, "sudden death was marked");
    CHECK(tSkipped > 0, "the last card can be skipped");
    CHECK(tCompared > 0 && tTakeover > 0 && tLeave > 0 && tLatePlayed > 0,
          "machines came, went and were compared");
}

static long Setting(const char *name, long usual)
{
    const char *e = getenv(name);

    return e != 0 ? atol(e) : usual;
}

#if defined(CASES_ONLY)
int main(void)
{
    Cases();
    return TEST_RESULT();
}
#elif defined(DIGEST_ONLY)
int main(void)
{
    TestDigest();
    return TEST_RESULT();
}
#else
int main(int argc, char **argv)
{
    const char *part = argc > 1 ? argv[1] : "";
    int all = !*part;

    tracing = Setting("SIM_TRACE", 0) > 1;
    slowOnly = Setting("SIM_SLOW", 0) != 0;
    longFrames = Setting("SIM_LONG", 0) != 0;
    printf("test_sim %s\n", part);
    if (all) Cases();
    if ((all && !getenv("SIM_SEED")) || !strcmp(part, "known")) Known();
    if (!strcmp(part, "matches") && argc == 4)
        Matches(atol(argv[2]), atol(argv[3]));
    served = !strcmp(part, "served") && argc == 4;
    wrapped = !strcmp(part, "wrapped") && argc == 4;
    if (served || wrapped) Matches(atol(argv[2]), atol(argv[3]));
    if (all)
        Matches(Setting("SIM_SEED", 1), Setting("SIM_SEEDS", 800));
    if (all || tMatches) Totals();
    if (!strcmp(part, "fuzz") && argc == 4)
        Fuzz(atol(argv[3]), (unsigned long)atol(argv[2]));
    if (all)
        Fuzz(Setting("SIM_FUZZ", 200000), 99);
    if (g_checks == 0) {
        printf("no part of that name\n");
        return 2;
    }
    return TEST_RESULT();
}
#endif
