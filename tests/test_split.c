/*
 * test_split.c -- Machines that do not see the same: one hears what another
 * does not, messages overtake each other, or somebody says what he may not.
 */
#include "one_machine.h"

/* HER bomb `id` at (1,1), as she tells of it. */
static void HerBomb(int id, int range, int pierce)
{
    unsigned char m[8];

    NetWire_PutU16(m, ROUND);
    m[2] = (unsigned char)(SLOT_HER * BOMBS_PER_SLOT + id);
    m[3] = SLOT_HER;
    m[4] = (unsigned char)(gC->a[SLOT_HER].tx / UNIT);
    m[5] = (unsigned char)(gC->a[SLOT_HER].ty / UNIT);
    m[6] = (unsigned char)range;
    m[7] = (unsigned char)pierce;
    Hear(HER, MSG_BOMB, m, 8);
}

static int HerBombs(void)
{
    int i, n = 0;

    for (i = 0; i < BOMBS_PER_SLOT; i++)
        n += gC->bombs[SLOT_HER * BOMBS_PER_SLOT + i].on;
    return n;
}

/* A round with somebody else, the referee, faster than the three of us. */
#define REFEREE 0x0A000005UL
static void BeginUnder(void)
{
    unsigned char m[START_BYTES];

    Wait();
    Session_PeerUp(REFEREE, "ref", now);
    PutStartOf(m, ROUND, 0);
    PutSeat(m, SLOT_BOT, REFEREE, KIND_HUMAN, 3);
    Hear(REFEREE, MSG_START, m, START_BYTES);
    NetWire_PutU16(m, ROUND);
    Hear(REFEREE, MSG_READY, m, 2);
    Hear(HER, MSG_READY, m, 2);
    Hear(HIM, MSG_READY, m, 2);
    while (gC->phase == PHASE_WAIT && now - clockFrom < 1000) {
        Hear(REFEREE, 0xFF, 0, 0);
        Tick(1);
    }
    CHECK(gC->phase == PHASE_PLAY && gC->order[gC->refIdx] == REFEREE, "in play");
}

/* The referee's SYNC, sent as somebody else's. */
static int OwnSync(unsigned char *m)
{
    const Sent *s;
    int len;

    nSent = 0;
    Session_SendSync(0);
    s = Last(MSG_SYNC);
    len = s->len;
    memcpy(m, s->data, (size_t)len);
    return len;
}

#define OUT_AT (2 + 2 * MASK_BYTES + 2 * (MAP_ROWS - 2))

/* She has lost the referee and calls herself one; he still hears it, and so
 * do I: nothing of hers counts.  When I hear nothing of it either, it does. */
static void TestLinkCut(void)
{
    unsigned char m[MSG_MAXLEN], end[END_BYTES];
    int len, i;

    BeginUnder();
    len = OwnSync(m);
    m[OUT_AT] |= 1 << SLOT_BOT;
    Hear(HER, MSG_SYNC, m, len);
    CHECK(gC->a[SLOT_BOT].alive, "whom I hear is not dead because she says so");
    CHECK_EQ(gC->order[gC->refIdx], REFEREE, "nor is she the referee");
    memset(end, 0, sizeof(end));
    NetWire_PutU16(end, ROUND);
    end[2] = 1;
    end[3] = SLOT_HER;
    end[4 + SLOT_HER] = 3;
    end[8] = 1;
    Hear(HER, MSG_END, end, END_BYTES);
    CHECK(gC->phase == PHASE_PLAY && !gC->scores[SLOT_HER], "nor does she end the round");
    end[2] = 0;
    Hear(HER, MSG_END, end, END_BYTES);
    CHECK_EQ(gC->phase, PHASE_SCORE, "what the referee decided she may pass on");
    BeginUnder();
    for (i = 0; i <= SUSPECT_TICKS; i++) Tick(1);
    Hear(HER, MSG_SYNC, m, len);
    CHECK(!gC->a[SLOT_BOT].alive, "nobody hears it any more");
    /* a referee takes no result from one who comes after it */
    Begin(1);
    end[2] = 1;
    Hear(HER, MSG_END, end, END_BYTES);
    CHECK_EQ(gC->phase, PHASE_PLAY, "nobody ends my round");
    end[2] = 0;
    Hear(HER, MSG_END, end, END_BYTES);
    CHECK_EQ(gC->phase, PHASE_PLAY, "not even in my name");
}

/* While all wait for each other somebody goes: the referee tells the rest at
 * once, and they do not wait for him either. */
static void TestGoneWaiting(void)
{
    unsigned char m[START_BYTES], sync[MSG_MAXLEN];
    int len;

    Wait();
    PutStartOf(m, ROUND, 1);
    Hear(HER, MSG_START, m, START_BYTES);
    nSent = 0;
    Session_PeerDown(HIM);
    CHECK(Last(MSG_SYNC) != 0, "the referee says so");
    len = Last(MSG_SYNC) ? Last(MSG_SYNC)->len : 0;
    if (len) memcpy(sync, Last(MSG_SYNC)->data, (size_t)len);
    Wait();
    PutStartOf(m, ROUND, 0);
    Hear(HER, MSG_START, m, START_BYTES);
    NetWire_PutU16(m, ROUND);
    Hear(HER, MSG_READY, m, 2);
    Tick(1);
    CHECK_EQ(gC->countAt, 0, "he is not ready");
    if (len) Hear(HER, MSG_SYNC, sync, len);
    Tick(1);
    CHECK(gC->countAt != 0, "nobody waits for him now");
    CHECK(Session_SlotLeft(SLOT_HIM) && !Session_SlotLeft(SLOT_HER), "who it was");
}

/* The referee's word that a bomb blew up comes before its owner's that he laid
 * it: it must not lie there again.  His next one of that number does. */
static void TestLateBomb(void)
{
    unsigned char m[BLAST_MAX];
    int known;

    for (known = 0; known < 3; known++) {
        BeginUnder();
        if (known == 1) HerBomb(0, 1, 0);
        if (known == 2) {           /* the referee's SYNC told of it first */
            Round_AddBomb(SLOT_HER * BOMBS_PER_SLOT, 1, 1, 1, 0);
        }
        memset(m, 0, sizeof(m));
        NetWire_PutU16(m, ROUND);
        m[2] = SLOT_HER * BOMBS_PER_SLOT;
        m[3] = (unsigned char)(gC->a[SLOT_HER].tx / UNIT);
        m[4] = (unsigned char)(gC->a[SLOT_HER].ty / UNIT);
        if (known == 2) m[3] = m[4] = 1;
        m[5] = SLOT_HER;
        Hear(REFEREE, MSG_BLAST, m, BLAST_HEAD);
        CHECK_EQ(HerBombs(), 0, "it blew up");
        if (known != 1) {
            HerBomb(0, 1, 0);
            CHECK_EQ(HerBombs(), 0, "and stays so");
        }
        HerBomb(0, 1, 0);
        CHECK_EQ(HerBombs(), 1, "her next one lies there");
    }
    /* nor does it stay away if the first never comes */
    BeginUnder();
    Hear(REFEREE, MSG_BLAST, m, BLAST_HEAD);
    for (known = 0; known < FUSE_TICKS; known++) {
        Hear(REFEREE, 0xFF, 0, 0);
        Tick(1);
    }
    HerBomb(0, 1, 0);
    CHECK_EQ(HerBombs(), 1, "a much later one is a new one");
}

/* Two lead at once, and one of them has played eleven rounds before. */
static void TestStartsApart(void)
{
    unsigned char m[START_BYTES];
    int hers;

    for (hers = ROUND - 10; hers <= ROUND + 10; hers += 20) {
        Wait();
        PutStartOf(m, ROUND, 0);
        Hear(HIM, MSG_START, m, START_BYTES);
        PutStartOf(m, hers, 0);
        Hear(HER, MSG_START, m, START_BYTES);
        CHECK_EQ(gC->round, hers, "the lower address's, whatever its number");
        /* the other way round, he being the fastest: first of the members */
        Wait();
        PutStartOf(m, ROUND, 0);
        PutSeat(m, SLOT_HIM, HIM, KIND_HUMAN, 3);
        Hear(HER, MSG_START, m, START_BYTES);
        NetWire_PutU16(m + 1, (unsigned short)hers);
        Hear(HIM, MSG_START, m, START_BYTES);
        CHECK_EQ(gC->round, ROUND, "and never the higher one's");
    }
}

/* What a referee does not take from a player. */
static void TestRules(void)
{
    unsigned char m[START_BYTES];

    Begin(1);
    HerBomb(0, 3, 1);
    CHECK(HerBombs() == 1 && gC->bombs[SLOT_HER * BOMBS_PER_SLOT].range == 1 &&
          !gC->bombs[SLOT_HER * BOMBS_PER_SLOT].pierce, "her blast is as I know it");
    HerBomb(1, 1, 0);
    CHECK_EQ(HerBombs(), 1, "one at a time, until she has found more");
    gC->a[SLOT_HER].bombsMax = 2;
    gC->a[SLOT_HER].tx = 7 * UNIT;
    gC->map.tiles[gC->a[SLOT_HER].ty / UNIT][7] = TILE_FLOOR;
    gC->map.tiles[1][1] = TILE_FLOOR;
    HerBomb(1, 1, 0);
    CHECK_EQ(HerBombs(), 2, "where she is");
    gC->a[SLOT_HER].bombsMax = 3;
    NetWire_PutU16(m, ROUND);
    m[2] = SLOT_HER * BOMBS_PER_SLOT + 2;
    m[3] = SLOT_HER;
    m[4] = 1;
    m[5] = 1;
    m[6] = 1;
    m[7] = 0;
    Hear(HER, MSG_BOMB, m, 8);
    CHECK_EQ(HerBombs(), 2, "not at the other end of the field");
    Begin(1);
    gC->a[SLOT_HER].alive = 0;
    HerBomb(0, 1, 0);
    CHECK_EQ(HerBombs(), 0, "not when she is out");
    Wait();
    PutStartOf(m, ROUND, 1);
    Hear(HER, MSG_START, m, START_BYTES);
    HerBomb(0, 1, 0);
    CHECK_EQ(HerBombs(), 0, "not before anybody can walk");
}

/* A START that would give the server a seat, or take it out of its lobby. */
static void TestServerStart(void)
{
    unsigned char m[START_BYTES];

    now = clockFrom;
    Session_Init(ME, "server", CLASS_SERVER, 7);
    Session_PeerUp(HER, "her", now);
    Session_EnterLobby();
    PutStartOf(m, ROUND, 0);
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "a server plays no match of others");
}

/* The clock of a Mac that has run for 414 days: who falls silent is noticed. */
static void TestLateClock(void)
{
    int i;

    clockFrom = LATE;
    Begin(0);
    for (i = 0; i < LIVENESS_TICKS + 2; i++) Session_Tick(++now, 1);
    CHECK(Session_IsReferee(), "after five seconds, as ever");
    clockFrom = 10000;
}

int main(void)
{
    printf("split:\n");
    TestLinkCut();
    TestGoneWaiting();
    TestLateBomb();
    TestStartsApart();
    TestRules();
    TestServerStart();
    TestLateClock();
    return TEST_RESULT();
}
