/*
 * test_powerups.c -- notes/powerups.md, one rule at a time: two machines in
 * one process, messages held until the test delivers them, so that what
 * crosses what is chosen, not left to chance.
 */
#include "core.h"
#include "net_wire.h"
#include "tilemap.h"
#include "test_util.h"
#include <string.h>

#define QUEUE_MAX 256

typedef struct {
    int           src, len;
    unsigned char type;
    unsigned char data[MSG_MAXLEN];
} Packet;

static Core cores[2];
static int cur, nq;
static Packet queue[QUEUE_MAX];
static long now;

static unsigned long Ip(int i)
{
    return 0x0A000002UL + (unsigned long)i;
}

static void Use(int i)
{
    cur = i;
    gC = &cores[i];
}

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    (void)ip;
    CHECK(len >= 0 && len <= MSG_MAXLEN, "message fits");
    if (nq >= QUEUE_MAX || len > MSG_MAXLEN) return;
    queue[nq].src = cur;
    queue[nq].type = type;
    queue[nq].len = len;
    memcpy(queue[nq].data, data, (size_t)len);
    nq++;
}

/* Everything on the way from machine `src` arrives. */
static void DeliverFrom(int src)
{
    int i = 0;

    while (i < nq) {
        Packet p = queue[i];

        if (p.src != src) {
            i++;
            continue;
        }
        memmove(queue + i, queue + i + 1,
                (size_t)(nq - i - 1) * sizeof(Packet));
        nq--;
        Use(1 - src);
        Session_Message(Ip(src), p.type, p.data, p.len, now);
    }
}

static void Deliver(void)
{
    while (nq) {
        DeliverFrom(0);
        DeliverFrom(1);
    }
}

/* One machine lives one tick; nothing is delivered. */
static void Step(int i)
{
    Use(i);
    gC->events = 0;
    Session_Tick(++now, 1);
}

static void Run(int ticks)
{
    while (ticks-- > 0) {
        Step(0);
        Step(1);
        Deliver();
    }
}

/* Two humans in a round, machine 0 the referee, the board bare of crates
 * and the two of them in opposite corners. */
static void Start(void)
{
    int i, r, c;

    nq = 0;
    now = 1000;
    memset(cores, 0, sizeof(cores));
    for (i = 0; i < 2; i++) {
        Use(i);
        Session_Init(Ip(i), "p", i ? 1 : 2, 7UL);
    }
    for (i = 0; i < 2; i++) {
        Use(i);
        Session_PeerUp(Ip(1 - i), "p", now);
        Session_EnterLobby();
        gC->ready = 1;
        Session_Changed();
    }
    for (i = 0; i < 3000 && (cores[0].phase != PHASE_PLAY ||
                             cores[1].phase != PHASE_PLAY); i++)
        Run(1);
    CHECK(cores[0].phase == PHASE_PLAY && cores[1].phase == PHASE_PLAY,
          "round running");
    for (i = 0; i < 2; i++) {
        for (r = 0; r < MAP_ROWS; r++) {
            for (c = 0; c < MAP_COLS; c++) {
                if (cores[i].map.tiles[r][c] == TILE_BLOCK)
                    cores[i].map.tiles[r][c] = TILE_FLOOR;
            }
        }
    }
}

static void Place(int slot, int col, int row)
{
    int i;

    for (i = 0; i < 2; i++) {
        cores[i].a[slot].x = cores[i].a[slot].tx = (short)(col * UNIT);
        cores[i].a[slot].y = cores[i].a[slot].ty = (short)(row * UNIT);
    }
}

/* A crate tile of the map with `want` under it, opened on both machines.
 * The contents come from the seed, so look for a seed that has one. */
static int Item(int want, int *col, int *row)
{
    unsigned long seed;
    int i, r, c;

    for (seed = 1; seed < 500; seed++) {
        Use(0);
        gC->seed = seed;
        Round_HidePowerups();
        for (r = 1; r < MAP_ROWS - 1; r++) {
            for (c = 1; c < MAP_COLS - 1; c++) {
                if (!Map_HasBlock(c, r) || MASK_GET(gC->taken,
                    r * MAP_COLS + c) || Round_Powerup(c, r) != want)
                    continue;
                for (i = 0; i < 2; i++) {
                    Use(i);
                    gC->seed = seed;
                    Round_HidePowerups();
                }
                *col = c;
                *row = r;
                return 1;
            }
        }
    }
    CHECK(0, "no such item on this map");
    return 0;
}

/* Put slot on an item and let everything about it arrive. */
static void Give(int slot, int want)
{
    int c, r;

    if (!Item(want, &c, &r)) return;
    Place(slot, c, r);
    Run(3);
    CHECK(MASK_GET(cores[0].taken, r * MAP_COLS + c) &&
          MASK_GET(cores[1].taken, r * MAP_COLS + c), "item gone on both");
    Place(slot, slot ? MAP_COLS - 2 : 1, slot ? MAP_ROWS - 2 : 1);
}

/* Flame on one tile of machine i's board, as a blast of range 0 leaves. */
static void Flame(int i, int col, int row)
{
    static const unsigned char none[4] = { 0, 0, 0, 0 };

    Use(i);
    Round_Blast(BOMBS_PER_SLOT - 1, col, row, 0, none);
}

static int Holds(int slot, int i)
{
    Use(i);
    return Round_HasShield(slot);
}

static void test_drop_rates(void)
{
    static const int kWant[7] = { 61, 12, 12, 8, 0, 3, 4 };
    long got[7], n = 0, seed;
    int r, c, k, shields = 0, players = 0;

    printf("test_drop_rates\n");
    Start();
    memset(got, 0, sizeof(got));
    memset(cores[0].taken, 0, MASK_BYTES);
    Use(0);
    for (k = 0; k < MAX_PLAYERS; k++) {
        if (gC->a[k].kind != KIND_NONE) players++;
    }
    for (seed = 1; seed <= TIMES(3000); seed++) {
        gC->seed = (unsigned long)seed * 2654435761UL;
        Round_HidePowerups();
        shields = 0;
        for (r = 0; r < MAP_ROWS; r++) {
            for (c = 0; c < MAP_COLS; c++) {
                if (!Map_HasBlock(c, r)) continue;
                k = Round_Powerup(c, r);
                if (k == PW_SHIELD) {
                    shields++;
                    continue;
                }
                got[k]++;
                n++;
            }
        }
        CHECK(shields == (players > 2 ? 2 : 1), "shields in a round");
    }
    for (k = 0; k < 7; k++) {
        long pc = (got[k] * 200 / n + 1) / 2;
        CHECK(pc >= kWant[k] - 1 && pc <= kWant[k] + 1, "drop rate");
    }
}

static void test_shield_takes_one_hit(void)
{
    int k;

    printf("test_shield_takes_one_hit\n");
    Start();
    CHECK(!Holds(1, 0) && !Holds(1, 1), "no shield at the start");
    Give(1, PW_SHIELD);
    CHECK(Holds(1, 0) && Holds(1, 1), "both see the shield");
    Flame(1, MAP_COLS - 2, MAP_ROWS - 2);
    Step(1);
    CHECK(cores[1].a[1].alive && !Holds(1, 1), "broken, not dead");
    CHECK(cores[1].events & (1 << EV_SHIELD_HIT), "heard at home");
    Use(1);
    CHECK(gC->a[1].safeT > 80, "safe for a while");
    Use(0);
    gC->events = 0;
    DeliverFrom(1);
    CHECK(cores[0].events & (1 << EV_SHIELD_HIT), "heard over there");
    CHECK(!Holds(1, 0), "gone there too");
    for (k = 0; k < SHIELD_SAFE_TICKS - 5; k++) {
        cores[1].flameT[MAP_ROWS - 2][MAP_COLS - 2] = 10;
        cores[1].lit |= 1 << (MAP_ROWS - 2);
        Run(1);
    }
    CHECK(cores[0].a[1].alive && cores[1].a[1].alive, "no flame hurts yet");
    for (k = 0; k < 10; k++) {
        cores[1].flameT[MAP_ROWS - 2][MAP_COLS - 2] = 10;
        cores[1].lit |= 1 << (MAP_ROWS - 2);
        Run(1);
    }
    CHECK(!cores[0].a[1].alive && !cores[1].a[1].alive, "the next one does");
}

static void test_wall_beats_shield(void)
{
    printf("test_wall_beats_shield\n");
    Start();
    Give(1, PW_SHIELD);
    Use(1);
    gC->closed = 1;
    gC->map.tiles[MAP_ROWS - 2][MAP_COLS - 2] = TILE_WALL;
    Run(2);
    CHECK(!cores[0].a[1].alive && !cores[1].a[1].alive, "crushed");
}

static void test_one_shield_at_a_time(void)
{
    printf("test_one_shield_at_a_time\n");
    Start();
    Give(1, PW_SHIELD);
    Give(1, PW_SHIELD);
    CHECK_EQ(cores[0].a[1].shields, 1, "second one only disappears");
    CHECK_EQ(cores[1].a[1].shields, 1, "second one only disappears");
    Flame(1, MAP_COLS - 2, MAP_ROWS - 2);
    Run(1);
    CHECK(!Holds(1, 0) && !Holds(1, 1), "one hit and it is gone");
    Run(SHIELD_SAFE_TICKS);
    Give(1, PW_SHIELD);
    CHECK(Holds(1, 0) && Holds(1, 1), "a new one after that");
}

/* Hit while the grant of the first shield is still on the way: it dies, and
 * both agree. */
static void test_hit_before_grant(void)
{
    int c, r;

    printf("test_hit_before_grant\n");
    Start();
    if (!Item(PW_SHIELD, &c, &r)) return;
    Place(1, c, r);
    Step(1);                       /* claims */
    Flame(1, c, r);
    Step(1);                       /* and is hit, not yet granted */
    Deliver();
    Run(3);
    CHECK(!cores[0].a[1].alive && !cores[1].a[1].alive, "both see it die");
}

/* The second shield's claim and the hit on the first cross: whichever the
 * referee hears first, the machines end up alike. */
static void test_hit_crosses_pickup(void)
{
    int hitFirst, c, r;

    printf("test_hit_crosses_pickup\n");
    for (hitFirst = 0; hitFirst < 2; hitFirst++) {
        Start();
        Give(1, PW_SHIELD);
        if (!Item(PW_SHIELD, &c, &r)) return;
        if (hitFirst) {
            Flame(1, MAP_COLS - 2, MAP_ROWS - 2);
            Step(1);
        }
        Place(1, c, r);
        Step(1);                   /* claim sent */
        if (!hitFirst) {
            Flame(1, c, r);
            Step(1);               /* hit sent after it */
        }
        Deliver();
        Run(3);
        CHECK(cores[1].a[1].alive && cores[0].a[1].alive, "lives");
        CHECK_EQ(Holds(1, 0), hitFirst, "a shield only if the hit came first");
        CHECK_EQ(Holds(1, 1), hitFirst, "and the same on both");
    }
}

/* A HIT that is lost with its connection is mended by any SYNC. */
static void test_sync_carries_powers(void)
{
    printf("test_sync_carries_powers\n");
    Start();
    Give(1, PW_SHIELD);
    Give(1, PW_PIERCE);
    Flame(1, MAP_COLS - 2, MAP_ROWS - 2);
    Step(1);
    nq = 0;                        /* the HIT never arrives */
    CHECK(Holds(1, 0), "the other has not heard");
    Use(1);
    Session_SendSync(0);
    DeliverFrom(1);
    CHECK(!Holds(1, 0), "now it has");
    CHECK(cores[0].a[1].pierce, "pierce");

    /* a machine that knows nothing learns all of it */
    cores[0].a[1].shields = 0;
    cores[0].a[1].broken = cores[0].a[1].pierce = 0;
    Use(1);
    Session_SendSync(0);
    DeliverFrom(1);
    CHECK_EQ(cores[0].a[1].shields, 1, "shields taken");
    CHECK_EQ(cores[0].a[1].broken, 1, "shields broken");
    CHECK(cores[0].a[1].pierce, "pierce");
}

static void Crates(int col, int row, int n)
{
    int i, k;

    for (i = 0; i < 2; i++) {
        for (k = 0; k < n; k++)
            cores[i].map.tiles[row][col + k] = TILE_BLOCK;
    }
}

/* Machine 1 drops a bomb at the left end of row 1, two crates to its right. */
static void Bombing(int pierce)
{
    int k;

    Start();
    if (pierce) Give(1, PW_PIERCE);
    cores[0].a[1].range = cores[1].a[1].range = 4;
    Crates(2, 1, 2);
    Place(0, MAP_COLS - 2, MAP_ROWS - 2);
    Place(1, 1, 1);
    Use(1);
    gC->inBomb[0] = 1;
    Step(1);
    gC->inBomb[0] = 0;
    Deliver();
    Place(1, 1, 5);
    for (k = 0; k < FUSE_TICKS + 5; k++) Run(1);
}

static void test_pierce(void)
{
    int pierce, i;

    printf("test_pierce\n");
    for (pierce = 0; pierce < 2; pierce++) {
        Bombing(pierce);
        for (i = 0; i < 2; i++) {
            CHECK_EQ(cores[i].map.tiles[1][2], TILE_FLOOR, "first crate");
            CHECK_EQ(cores[i].map.tiles[1][3],
                     pierce ? TILE_FLOOR : TILE_BLOCK, "second crate");
            CHECK_EQ(cores[i].flameT[1][5] != 0, pierce, "flame goes on");
        }
    }
    /* walls still stop it */
    Start();
    Use(0);
    CHECK_EQ(Round_Reach(1, 2, 3, 4, 1), 0, "wall beside");
    CHECK_EQ(Round_Reach(1, 1, 2, 4, 1), 0, "edge wall");
}

/* ---- Kicking bombs ---- */

/* Slot 1, on machine 1, stands left of a bomb at (3,1) and pushes right for
 * `ticks`.  Returns the bomb's column on machine 0. */
static int PushBomb(int kick, int fuse, int ticks)
{
    int i;

    Start();
    if (kick) Give(1, PW_KICK);
    Place(0, 1, MAP_ROWS - 2);
    Place(1, 2, 1);
    for (i = 0; i < 2; i++) {
        Use(i);
        Round_AddBomb(0, 3, 1, 1, 0);
        gC->bombs[0].fuse = (short)fuse;
    }
    Use(1);
    gC->inDx[0] = 1;
    Run(ticks);
    Use(1);
    gC->inDx[0] = 0;
    return cores[0].bombs[0].col;
}

static void SameBomb(int col)
{
    int i, c, n;

    for (i = 0; i < 2; i++) {
        CHECK_EQ(cores[i].bombs[0].col, col, "bomb's column");
        CHECK_EQ(cores[i].bombs[0].row, 1, "bomb's row");
        for (c = n = 0; c < MAP_COLS; c++) n += cores[i].bombGrid[1][c];
        CHECK_EQ(n, 1, "one bomb in the row");
        CHECK_EQ(cores[i].bombGrid[1][col], 1, "and it is there");
    }
}

static void test_kick(void)
{
    printf("test_kick\n");
    CHECK_EQ(PushBomb(0, 150, 4), 3, "no boot, no kick");
    SameBomb(3);
    CHECK_EQ(PushBomb(1, 150, 4), MAP_COLS - 2, "to the far wall");
    SameBomb(MAP_COLS - 2);
    CHECK(cores[0].bombs[0].slideT > 0, "still sliding to look at");
    CHECK_EQ(cores[1].bombs[0].slideC, 1, "rightwards");
    Run((MAP_COLS - 5) * SLIDE_TICKS);
    CHECK_EQ(cores[1].bombs[0].slideT, 0, "and then it rests");
    /* it never gets further than its fuse lets it */
    CHECK_EQ(PushBomb(1, 8 * SLIDE_TICKS + 3, 1), 3 + 8, "a short fuse");
    CHECK_EQ(PushBomb(1, KICK_FUSE_TICKS / 2, 1), 3, "too late to kick");
}

static void test_kick_stops(void)
{
    static const char *const what[3] = { "crate", "bomb", "player" };
    int k, i;

    printf("test_kick_stops\n");
    for (k = 0; k < 3; k++) {
        Start();
        Give(1, PW_KICK);
        Place(0, k == 2 ? 7 : 1, k == 2 ? 1 : MAP_ROWS - 2);
        Place(1, 2, 1);
        for (i = 0; i < 2; i++) {
            Use(i);
            Round_AddBomb(0, 3, 1, 1, 0);
            if (k == 0) gC->map.tiles[1][7] = TILE_BLOCK;
            if (k == 1) Round_AddBomb(1, 7, 1, 1, 0);
        }
        Use(0);
        Round_RefKick(1, 3, 1, DIR_RIGHT);
        Deliver();
        for (i = 0; i < 2; i++)
            CHECK_EQ(cores[i].bombs[0].col, 6, what[k]);
    }
    /* nonsense from the network does nothing */
    Use(0);
    Round_RefKick(1, 200, 1, DIR_RIGHT);
    Round_RefKick(1, 6, 1, 9);
    Round_RefKick(0, 6, 1, DIR_LEFT);
    Round_RefKick(1, 2, 2, DIR_LEFT);
    CHECK_EQ(cores[0].bombs[0].col, 6, "not moved");
}

/* SLIDE may overtake the owner's BOMB. */
static void test_kick_orders(void)
{
    printf("test_kick_orders\n");
    Start();
    Use(1);
    Round_SlideBomb(0, 8, 1);
    CHECK(!gC->bombs[0].on && !gC->bombGrid[1][8], "no bomb yet");
    Round_AddBomb(0, 3, 1, 1, 0);
    CHECK_EQ(gC->bombs[0].col, 8, "straight to where it slid");
    CHECK_EQ(gC->bombGrid[1][3], 0, "nothing left behind");
    Round_AddBomb(0, 3, 1, 1, 0);
    CHECK_EQ(gC->bombs[0].col, 3, "the next one stays");
}

/* ---- Bombs are in the way ---- */

#define LANE 6   /* the bomb's place along a cleared row or column */

/* Machine 1's own player walks `d` along a cleared lane holding one bomb or
 * two, starting `off` units from the first.  Returns how far along the lane
 * he ends, from the first bomb.  His middle must never come onto a bomb. */
static int WalkBombs(int down, int bombs, int owner, int off, int d, int dt)
{
    const Actor *a;
    int i, t, k, pos, tile, was;

    Use(1);
    for (i = 1; i < (down ? MAP_ROWS : MAP_COLS) - 1; i++)
        gC->map.tiles[down ? i : 1][down ? 1 : i] = TILE_FLOOR;
    for (k = 0; k < MAX_BOMBS; k++) gC->bombs[k].on = 0;
    memset(gC->bombGrid, 0, sizeof(gC->bombGrid));
    memset(gC->flameT, 0, sizeof(gC->flameT));
    a = &gC->a[1];
    gC->a[1].x = (short)(down ? UNIT : LANE * UNIT + off);
    gC->a[1].y = (short)(down ? LANE * UNIT + off : UNIT);
    gC->a[1].accum = 0;
    for (k = 0; k < bombs; k++)
        Round_AddBomb(owner * BOMBS_PER_SLOT + k, down ? 1 : LANE + k,
                      down ? LANE + k : 1, 1, 0);
    was = (LANE * UNIT + off + UNIT / 2) / UNIT;
    for (t = 0; t < 48; t += dt) {
        gC->inDx[0] = (signed char)(down ? 0 : d);
        gC->inDy[0] = (signed char)(down ? d : 0);
        gC->events = 0;
        now += dt;
        Session_Tick(now, (short)dt);
        pos = down ? a->y : a->x;
        tile = (pos + UNIT / 2) / UNIT;
        CHECK(tile == was || tile < LANE || tile >= LANE + bombs,
              "never onto a bomb");
        was = tile;
    }
    return (down ? a->y : a->x) - LANE * UNIT;
}

/* Back to the start of the round, for the many walks. */
static Core first[2];

static void Again(void)
{
    memcpy(cores, first, sizeof(cores));
    nq = 0;
}

static void WalkOne(int down, int owner, int dt)
{
    int off, d, end, on;

    for (off = -UNIT; off <= UNIT; off += EACH(16)) {
        for (d = -1; d <= 1; d += 2) {
            Again();
            end = WalkBombs(down, 1, owner, off, d, dt);
            on = off >= -UNIT / 2 && off < UNIT / 2;
            if (on || off * d > 0)
                CHECK((end - off) * d > 0 && (end * d >= UNIT), "steps off");
            else
                CHECK_EQ(end, off, "held at the bomb's edge");
        }
    }
}

/* Two side by side: from anywhere there is a way out, and no way across. */
static void WalkTwo(int down, int dt)
{
    int off, back, on;

    for (off = -UNIT; off <= 2 * UNIT; off += EACH(16)) {
        Again();
        back = WalkBombs(down, 2, 0, off, -1, dt);
        Again();
        on = WalkBombs(down, 2, 0, off, 1, dt);
        CHECK(back <= -UNIT || on >= 2 * UNIT, "a way out");
        if (off < UNIT / 2) CHECK(back <= -UNIT, "out on the near side");
        else CHECK(on >= 2 * UNIT, "out on the far side");
    }
}

static void test_bombs_block(void)
{
    static const int kDt[4] = { 1, 2, 10, 30 };
    int i, down;

    printf("test_bombs_block\n");
    Start();
    memcpy(first, cores, sizeof(first));
    for (i = 0; i < 4; i++) {
        for (down = 0; down <= 1; down++) {
            WalkOne(down, 1, kDt[i]);   /* his own bomb */
            WalkOne(down, 0, kDt[i]);   /* someone else's */
            WalkTwo(down, kDt[i]);
        }
    }
}

static void test_new_round_clears(void)
{
    const Actor *a;

    printf("test_new_round_clears\n");
    Start();
    Give(1, PW_SHIELD);
    Give(1, PW_PIERCE);
    Use(1);
    Round_Setup();
    a = &gC->a[1];
    CHECK(!a->shields && !a->broken && !a->pierce && !a->safeT,
          "nothing carries over");
}

/* The largest SYNC there can be still fits a message. */
static void test_full_sync_fits(void)
{
    int k;

    printf("test_full_sync_fits\n");
    Start();
    Use(0);
    for (k = 0; k < MAX_BOMBS; k++)
        Round_AddBomb(k, 1 + k % (MAP_COLS - 2), 1 + 2 * (k / 13), 2, 1);
    nq = 0;
    Session_SendSync(0);
    CHECK_EQ(nq, 1, "sent");
    CHECK(queue[0].len <= MSG_MAXLEN, "fits");
    for (k = 0; k < MAX_BOMBS; k++) cores[1].bombs[k].on = 0;
    memset(cores[1].bombGrid, 0, sizeof(cores[1].bombGrid));
    cores[1].watching = 1;
    DeliverFrom(0);
    for (k = 0; k < MAX_BOMBS; k++)
        CHECK(cores[1].bombs[k].on && cores[1].bombs[k].pierce &&
              cores[1].bombs[k].range == 2, "bomb arrives whole");
}

/* A watcher's clock is the referee's, and off until SYNC brings it. */
static void test_watcher_clock(void)
{
    printf("test_watcher_clock\n");
    Start();
    cores[1].watching = 1;
    cores[1].playStart = now - SUDDEN_DEATH_TICKS;
    Use(0);
    cores[0].playStart = cores[0].now - 3000;
    nq = 0;
    Session_SendSync(0);
    DeliverFrom(0);
    CHECK_EQ(cores[1].now - cores[1].playStart, 3000, "the referee's time");
    /* a referee not yet playing says nothing of the clock */
    Use(0);
    cores[0].phase = PHASE_WAIT;
    cores[0].playStart = cores[0].now - 10;
    Session_SendSync(0);
    DeliverFrom(0);
    CHECK_EQ(cores[1].now - cores[1].playStart, 3000, "unchanged");
    /* a player keeps its own */
    Start();
    Use(0);
    cores[0].playStart = cores[0].now - 3000;
    cores[1].playStart = now - 2990;
    nq = 0;
    Session_SendSync(0);
    DeliverFrom(0);
    CHECK_EQ(now - cores[1].playStart, 2990, "a player's own clock");
}

/* A slow Mac's bot will not walk its old path into a blast that is due. */
static int Stepped(int speedClass, int fuse)
{
    Bot *b;
    signed char dx = 0, dy = 0;
    unsigned char bomb;
    int i;

    Start();
    Use(0);
    gC->myClass = (unsigned char)speedClass;
    for (i = 1; i < 8; i++) gC->map.tiles[1][i] = TILE_FLOOR;
    Place(0, 1, 1);
    Round_AddBomb(0, 3, 1, 1, 0);
    gC->bombs[0].fuse = (short)fuse;
    b = &gC->bot[0];
    b->path[0] = (unsigned char)(MAP_COLS + 2);
    b->len = 1;
    b->pos = 0;
    Bot_Steer(0, 10, &dx, &dy, &bomb);
    return dx;
}

static void test_bot_not_rash(void)
{
    printf("test_bot_not_rash\n");
    CHECK_EQ(Stepped(0, 30), 0, "holds back");
    CHECK_EQ(Stepped(0, FUSE_TICKS), 1, "time enough");
    CHECK_EQ(Stepped(1, 30), 1, "a fast Mac plans often enough");
}

/* Frames as long as a Mac SE's: machine 0's player holds a direction for
 * `ticks`, `dt` at a time.  Returns how far it went. */
static int Hold(int dx, int ticks, short dt)
{
    int x0 = cores[0].a[0].x;

    Use(0);
    gC->inDx[0] = (signed char)dx;
    gC->inDy[0] = 0;
    for (; ticks > 0; ticks -= dt) {
        now += dt;
        Session_Tick(now, dt);
    }
    gC->inDx[0] = 0;
    return cores[0].a[0].x - x0;
}

/* ---- Blasts destroy pickups ---- */

#define BURN_ROW 5              /* an odd row: no walls, far from the spawns */

/* A flame pickup under (col, BURN_ROW) on both machines, in a crate or not. */
static void Lay(int col, int crate)
{
    int i;

    for (i = 0; i < 2; i++) {
        cores[i].map.tiles[BURN_ROW][col] =
            (unsigned char)(crate ? TILE_BLOCK : TILE_FLOOR);
        cores[i].drop[BURN_ROW * MAP_COLS + col] = PW_FLAME + 1;
    }
}

/* A bomb of slot 0 about to go off, on both. */
static void Bomb(int n, int col, int range, int pierce)
{
    int i;

    for (i = 0; i < 2; i++) {
        Use(i);
        Round_AddBomb(n, col, BURN_ROW, range, pierce);
        gC->bombs[n].fuse = 1;
    }
}

static int Burnt(int i, int col)
{
    return MASK_GET(cores[i].taken, BURN_ROW * MAP_COLS + col) != 0;
}

static int Told(int i, int col)
{
    int k;

    for (k = 0; k < cores[i].nBurnt; k++) {
        if (cores[i].burnCell[k] == BURN_ROW * MAP_COLS + col &&
            cores[i].burnItem[k] == PW_FLAME)
            return 1;
    }
    return 0;
}

static void Cool(void)
{
    Run(FLAME_TICKS + 5);
    cores[0].nBurnt = cores[1].nBurnt = 0;      /* Step drains the events */
}

static void test_blast_burns(void)
{
    int i;

    printf("test_blast_burns\n");
    Start();
    Use(0);
    Round_Burn(9, BURN_ROW);
    CHECK(!(gC->events & (1 << EV_BURN)), "an empty tile burns quietly");
    cores[0].drop[BURN_ROW * MAP_COLS + 11] = PW_FLAME + 1;
    Round_Burn(11, BURN_ROW);
    CHECK((gC->events & (1 << EV_BURN)) && Told(0, 11), "event raised");
    Start();

    /* its own crate's blast leaves it; the next one does not */
    Lay(5, 1);
    Bomb(0, 4, 1, 0);
    Run(3);
    for (i = 0; i < 2; i++)
        CHECK(!Burnt(i, 5) && !Told(i, 5), "survives its crate's blast");
    /* a second blast while those flames burn */
    Bomb(0, 4, 1, 0);
    Run(3);
    CHECK(!Burnt(0, 5) && !Burnt(1, 5), "safe while they burn");
    Cool();
    Bomb(0, 4, 1, 0);
    Run(3);
    for (i = 0; i < 2; i++) {
        CHECK(Burnt(i, 5) && Told(i, 5), "the next blast destroys it");
        Use(i);
        CHECK_EQ(Round_Powerup(5, BURN_ROW), PW_NONE, "gone");
    }

    /* two bombs of one chain, one breaking the crate */
    Cool();
    Lay(7, 1);
    Bomb(0, 6, 1, 0);
    Bomb(1, 8, 1, 0);
    Run(3);
    CHECK(!Burnt(0, 7) && !Burnt(1, 7), "survives the whole chain");

    /* the blast carries on through, and a piercing one too */
    Cool();
    Lay(4, 0);
    Lay(5, 0);
    Bomb(0, 3, 3, 1);
    Run(2);
    for (i = 0; i < 2; i++) {
        CHECK(Burnt(i, 4) && Burnt(i, 5), "both burnt");
        CHECK(cores[i].flameT[BURN_ROW][6] > 0, "flame goes past them");
    }
}

/* Slot 1 claims the pickup at column 5 from the far machine. */
static void FarClaim(void)
{
    Place(1, 5, BURN_ROW);
    Use(1);
    nq = 0;
    Step(1);
}

static void test_claim_against_blast(void)
{
    static Packet blast;
    int i, k, range;

    printf("test_claim_against_blast\n");
    /* the blast lands first: nothing to grant */
    Start();
    range = cores[0].a[1].range;
    Lay(5, 0);
    FarClaim();
    Bomb(0, 4, 1, 0);
    Step(0);
    for (k = 0; k < nq; k++) {
        if (queue[k].type == MSG_BLAST) blast = queue[k];
    }
    Run(3);
    CHECK(Burnt(0, 5) && Burnt(1, 5), "burnt");
    CHECK(cores[0].a[1].range == range && cores[1].a[1].range == range,
          "never granted");
    /* the same BLAST again tells nobody twice */
    cores[1].events = 0;
    cores[1].nBurnt = 0;
    Use(1);
    Session_Message(Ip(0), blast.type, blast.data, blast.len, now);
    CHECK(!(cores[1].events & (1 << EV_BURN)) && !cores[1].nBurnt,
          "a second copy is quiet");

    /* the claim lands first: granted, and never burnt */
    Start();
    cores[0].events = cores[1].events = 0;
    Lay(5, 0);
    FarClaim();
    DeliverFrom(1);
    Bomb(0, 4, 1, 0);
    Run(3);
    for (i = 0; i < 2; i++) {
        CHECK(cores[i].a[1].range == range + 1, "granted");
        CHECK(Burnt(i, 5) && !Told(i, 5), "not burnt as well");
    }

    /* a BLAST that never arrives: SYNC tells */
    Start();
    Lay(5, 0);
    Bomb(0, 4, 1, 0);
    Step(0);
    nq = 0;
    CHECK(Burnt(0, 5) && !Burnt(1, 5), "only the referee knows");
    Use(0);
    Session_SendSync(0);
    Deliver();
    CHECK(Burnt(1, 5), "SYNC carries it");
}

static void test_long_steps(void)
{
    int c, r, fine, coarse;

    printf("test_long_steps\n");
    Start();
    Place(0, 1, 1);
    fine = Hold(1, 60, 2);
    Start();
    Place(0, 1, 1);
    coarse = Hold(1, 60, 30);
    CHECK(fine > 4 * UNIT, "walked a long way");
    CHECK_EQ(coarse, fine, "as far in two frames as in thirty");

    Start();
    Place(0, 1, 1);
    Hold(-1, 30, 30);
    CHECK_EQ(cores[0].a[0].x, UNIT, "not through the wall");
    Use(0);
    gC->map.tiles[1][3] = TILE_BLOCK;
    Hold(1, 60, 30);
    CHECK_EQ(cores[0].a[0].x, 2 * UNIT, "not through a crate");

    /* a flame two tiles on burns out before the frame ends */
    Start();
    Place(0, 1, 1);
    Flame(0, 3, 1);
    Hold(1, 30, 30);
    CHECK(!cores[0].a[0].alive, "a flame crossed burns");

    /* one that arrived from the network just before a long frame */
    Start();
    Place(0, 3, 1);
    Flame(0, 3, 1);
    Hold(0, 30, 30);
    CHECK(!cores[0].a[0].alive, "a flame stood in burns");
    CHECK(cores[0].flameT[1][3] > 0, "and is seen once");

    /* a pickup passed by is taken */
    Start();
    if (Item(PW_PIERCE, &c, &r)) {
        cores[0].map.tiles[r][c - 1] = TILE_FLOOR;
        cores[0].map.tiles[r][c + 1] = TILE_FLOOR;
        Place(0, c > 1 ? c - 1 : c + 1, r);
        Hold(c > 1 ? 1 : -1, 30, 30);
        CHECK(MASK_GET(cores[0].taken, r * MAP_COLS + c), "taken in passing");
    }
}

/* What lies where is never sent: a machine with 64-bit longs must hide the
 * same things as a Mac SE.  The answers were worked out apart from the game. */
static void test_same_everywhere(void)
{
    static const struct { unsigned long seed; const char *item; } want[2] = {
        { 0x9ABCDEF1UL,
          "000000350001001230000203000300000060101301000"
          "000200110326001101000302605060020000000000021"
          "320006200100000000010200006000611310001300606"
          "360000101020205060100010000000303100220200200"
          "000152003220303" },
        { 0x00000007UL,
          "000132100010005100000006101002021200200020650"
          "312010206601022010313613500006131000002010032"
          "302012000100003016000102003600120023002000200"
          "000030000001032201100020002100300000000302030"
          "123200610020010" }
    };
    int n, cell, seen, wrong;

    Use(0);
    for (n = 0; n < 2; n++) {
        gC->seed = want[n].seed;
        gC->shieldAt[0] = gC->shieldAt[1] = -1;
        memset(gC->drop, 0, sizeof(gC->drop));
        memset(gC->roll, 0, sizeof(gC->roll));
        memset(gC->taken, 0, sizeof(gC->taken));
        for (cell = 0, seen = 0, wrong = 0; cell < MAP_CELLS; cell++) {
            int c = cell % MAP_COLS, r = cell / MAP_COLS;

            if (!Map_HasBlock(c, r)) continue;
            seen++;
            wrong += Round_Powerup(c, r) != want[n].item[cell] - '0';
        }
        CHECK(seen > 50, "crates to look under");
        CHECK(wrong == 0, "the same power-ups on every machine");
    }
}

/* The referee's SYNC told of a kicked bomb before its owner's BOMB came:
 * that must not put it back where it was laid. */
static void test_late_bomb(void)
{
    int slot = 0, id;
    unsigned char m[8];

    Start();
    Use(1);
    while (slot < MAX_PLAYERS - 1 && gC->a[slot].ip != Ip(0)) slot++;
    id = slot * BOMBS_PER_SLOT;
    Round_AddBomb(id, 5, 1, 2, 0);
    gC->bombs[id].fuse = 50;
    memset(m, 0, sizeof(m));
    NetWire_PutU16(m, gC->round);
    m[2] = (unsigned char)id;
    m[3] = (unsigned char)slot;
    m[4] = 3;
    m[5] = 1;
    m[6] = 2;
    Session_Message(Ip(0), MSG_BOMB, m, sizeof(m), now);
    CHECK(gC->bombs[id].on && gC->bombs[id].col == 5, "bomb stays put");
    CHECK(gC->bombs[id].fuse == 50, "and keeps its fuse");
    Round_RemoveBomb(id);
    Session_Message(Ip(0), MSG_BOMB, m, sizeof(m), now);
    CHECK(gC->bombs[id].on && gC->bombs[id].col == 3, "a new one is laid");
}

/* Push slot 0 up from row 3 at x, into the pillars of row 2, for a while. */
static void PushUp(int x, int frame, int *endX, int *endY)
{
    int t;

    Start();
    Use(0);
    cores[0].a[0].x = (short)x;
    cores[0].a[0].y = 3 * UNIT;
    cores[0].inDy[0] = -1;
    for (t = 0; t < 40; t += frame) {
        Use(0);
        now += frame;
        Session_Tick(now, (short)frame);
        Deliver();
    }
    *endX = cores[0].a[0].x;
    *endY = cores[0].a[0].y;
}

/* Corridor 1 or 3 free, a pillar between them: a player is slid into the free
 * one unless all but squarely facing the pillar. */
static void test_corner_slide(void)
{
    static const int kFrom[] = { 26, 90, 128, 160, 176, 200, 240 };
    static const int kFrame[] = { 1, 9, 20 };    /* a fast Mac to a busy SE */
    int i, x, y, d, f, slid;

    for (i = 0; i < 3 * (int)(sizeof(kFrom) / sizeof(kFrom[0])); i++) {
        d = kFrom[i / 3];
        f = kFrame[i % 3];
        slid = d <= 176;
        PushUp(UNIT + d, f, &x, &y);        /* mostly by corridor 1 */
        CHECK(gC->map.tiles[2][2] == TILE_WALL, "a pillar where the test wants one");
        CHECK(slid ? x == UNIT && y < 3 * UNIT
                   : x == UNIT + d && y == 3 * UNIT, "left of a pillar");
        PushUp(3 * UNIT - d, f, &x, &y);    /* and by corridor 3 */
        CHECK(slid ? x == 3 * UNIT && y < 3 * UNIT
                   : x == 3 * UNIT - d && y == 3 * UNIT, "right of a pillar");
    }
}

int main(void)
{
    printf("== test_powerups ==\n");
    test_corner_slide();
    test_drop_rates();
    test_shield_takes_one_hit();
    test_wall_beats_shield();
    test_one_shield_at_a_time();
    test_hit_before_grant();
    test_hit_crosses_pickup();
    test_sync_carries_powers();
    test_pierce();
    test_kick();
    test_kick_stops();
    test_kick_orders();
    test_late_bomb();
    test_same_everywhere();
    test_bombs_block();
    test_new_round_clears();
    test_full_sync_fits();
    test_watcher_clock();
    test_bot_not_rash();
    test_long_steps();
    test_blast_burns();
    test_claim_against_blast();
    return TEST_RESULT();
}
