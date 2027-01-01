/*
 * test_session.c -- One machine among others: what it tells them and when,
 * whom it seats, who is the referee, when it gives somebody up (session.c).
 * What it takes from them is test_edge.c's.
 */
#include "one_machine.h"
#include "spark.h"

/* A LOBBY as `from` would send it */
static void HearLobby(unsigned long from, int ready, int phase, int cls)
{
    unsigned char m[LOBBY_LEN];

    memset(m, 0, sizeof(m));
    m[0] = BT_PROTOCOL_VERSION;
    m[1] = (unsigned char)ready;
    m[2] = 2;
    m[3] = 1;
    m[4] = (unsigned char)cls;
    m[5] = (unsigned char)phase;
    m[7] = 3;
    Hear(from, MSG_LOBBY, m, LOBBY_LEN);
}

/* ---- In the lobby ---- */

static void TestLobbySent(void)
{
    const Sent *s;
    int i;

    Wait();
    gC->ready = 1;
    gC->colour = 3;
    gC->nlocal = 2;
    gC->mapId = 2;
    gC->bestOf = 5;
    gC->bots = 1;
    gC->botLevel = 2;
    gC->teams = 1;
    gC->highRound = 0x1234;
    nSent = 0;
    Session_Changed();
    CHECK(Count(MSG_LOBBY, HER) == 1 && Count(MSG_LOBBY, HIM) == 1, "to each");
    s = Last(MSG_LOBBY);
    CHECK(s->len == LOBBY_LEN && s->data[16] == 1 && s->data[0] == BT_PROTOCOL_VERSION && s->data[1] == 1 &&
          s->data[2] == 3 && s->data[3] == 2 && s->data[4] == 1 &&
          s->data[5] == PHASE_LOBBY && s->data[6] == 2 && s->data[7] == 5 &&
          s->data[8] == 1 && s->data[9] == 2, "my choices");
    CHECK(NetWire_GetU32(s->data + 10) == s->to, "and how I see it");
    CHECK_EQ(NetWire_GetU16(s->data + 14), 0x1234, "the highest round heard of");
    gC->ready = 0;
    nSent = 0;
    for (i = 0; i < 10 * LOBBY_SEND_TICKS; i++) Tick(1);
    CHECK_EQ(Count(MSG_LOBBY, HER), 10, "once a second");
}

static void TestPeers(void)
{
    unsigned long ip;
    int i;

    Wait();
    CHECK(!strcmp(gC->myName, "me") && !strcmp(gC->peers[0].name, "her"), "names");
    Session_PeerUp(STRANGER, "Maximiliane Theodora", now);
    CHECK(!strcmp(gC->peers[2].name, "Maximiliane"), "a long name is cut");
    Session_PeerUp(ME, "me", now);
    Session_PeerUp(0, "nobody", now);
    CHECK_EQ(gC->peers[3].used, 0, "I am no peer of mine");
    for (ip = 1; ip <= 9; ip++) Session_PeerUp(ip, "x", now);
    for (i = 0; i < MAX_PEERS; i++) CHECK(gC->peers[i].used, "eight there is room for");
    CHECK(gC->peers[7].ip == 5, "and the ninth is not taken");
    Session_PeerDown(HER);
    Session_PeerUp(77, "new", now);
    CHECK(gC->peers[0].ip == 77, "one that went makes room");
    CHECK_EQ(gC->peers[0].lobbyAt, 0, "nothing left of the old one");
    /* ten seconds of silence and it is not counted on any more */
    HearLobby(77, 1, PHASE_MATCH, 1);
    now += LOBBY_FORGET_TICKS - 1;
    Session_Tick(now, 1);
    CHECK_EQ(gC->peers[0].ready, 1, "still known");
    Session_Tick(++now, 1);
    CHECK(!gC->peers[0].ready && !gC->peers[0].lobbyAt &&
          gC->peers[0].phase == PHASE_OFF, "forgotten");
}

/* Two against two needs four: bots take the seats that are free. */
static void TestTeamSeats(void)
{
    const Sent *s;
    int teams, i, seated;

    for (teams = 0; teams <= 1; teams++) {
        Wait();
        gC->teams = (unsigned char)teams;
        gC->ready = 1;
        nSent = 0;
        HearLobby(HER, 1, PHASE_LOBBY, 0);
        HearLobby(HIM, 1, PHASE_LOBBY, 0);
        for (i = 0; i < 200 && !Last(MSG_START); i++) Session_Tick(++now, 1);
        s = Last(MSG_START);
        CHECK(s && s->data[51] == teams, "said");
        CHECK_EQ(gC->mTeams, teams, "taken");
        for (i = seated = 0; i < 4; i++) seated += gC->a[i].kind != KIND_NONE;
        CHECK_EQ(seated, teams ? 4 : 3, "seats");
    }
}

/* I lead, having the lowest address: my START seats all who are ready, in
 * order of address, a bot in what is left, each in a colour of its own. */
static void TestStartSent(void)
{
    const Sent *s = 0;
    const unsigned char *m;
    int i, k;

    Wait();
    HearLobby(HIM, 1, PHASE_LOBBY, 0);
    HearLobby(HER, 0, PHASE_LOBBY, 3);
    gC->colour = 2;
    gC->bots = 1;
    gC->mapId = 1;
    gC->botLevel = 2;
    gC->bestOf = 5;
    gC->highRound = 700;
    gC->ready = 1;
    for (i = 0; i < 200; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "she is not ready");
    HearLobby(HER, 1, PHASE_LOBBY, 3);
    Session_Tick(now, 1);
    CHECK(Session_Leader() && !Session_LeaderPeer(), "I lead");
    for (i = 0; i < START_SETTLE_TICKS; i++) {
        CHECK_EQ(gC->phase, PHASE_LOBBY, "a second to change one's mind");
        Tick(1);
    }
    s = Last(MSG_START);
    CHECK(s && s->to == 0 && s->len == START_BYTES, "START to all");
    if (!s) return;
    m = s->data;
    CHECK(m[0] == BT_PROTOCOL_VERSION && NetWire_GetU16(m + 1) == 701 &&
          m[3] == 1 && m[4] == 5 && m[5] == 1 &&
          NetWire_GetU16(m + 6) == Map_Crc(1) && m[12] == 2 && m[13] == 0,
          "what was chosen, and a new number");
    for (i = 14; i < 18; i++) CHECK_EQ(m[i], 0, "no points yet");
    CHECK(NetWire_GetU32(m + SEATS_AT) == ME && NetWire_GetU32(m + SEATS_AT + 8) == HER &&
          NetWire_GetU32(m + SEATS_AT + 16) == HIM && m[SEATS_AT + 29] == KIND_BOT,
          "in order of address, then the bot");
    CHECK(m[SEATS_AT + 7] == 1 && m[SEATS_AT + 15] == 3 && m[SEATS_AT + 23] == 0,
          "how fast each is");
    for (i = 0; i < 4; i++)
        for (k = 0; k < i; k++)
            CHECK(m[SEATS_AT + 8 * i + 6] != m[SEATS_AT + 8 * k + 6], "its own colour");
    CHECK_EQ(m[SEATS_AT + 6], 2, "mine, as I am the first to choose");
    CHECK_EQ(gC->round, 701, "I take it myself");
    CHECK(gC->order[0] == HER && gC->order[1] == ME && gC->order[2] == HIM,
          "the fastest is the referee");
    CHECK_EQ(gC->nOrder, 3, "three machines");
}

/* I led too, not having heard her: hers is taken if her address is the lower
 * one, or she and I would play two different rounds. */
static void TestMineAndHers(void)
{
    unsigned char m[START_BYTES];
    int lower, i;

    for (lower = 0; lower <= 1; lower++) {
        Wait();
        HearLobby(HER, 1, PHASE_LOBBY, 1);
        HearLobby(HIM, 1, PHASE_LOBBY, 1);
        gC->ready = 1;
        for (i = 0; i <= START_SETTLE_TICKS; i++) Tick(1);
        CHECK(gC->phase == PHASE_WAIT && Last(MSG_START), "I lead");
        PutStartOf(m, gC->round, 0);
        NetWire_PutU32(m + 8, 0x7777UL);
        Session_PeerUp(ME - 1, "low", now);
        Hear(lower ? ME - 1 : HER, MSG_START, m, START_BYTES);
        CHECK_EQ(gC->seed == 0x7777UL, lower, "the lower address's");
    }
}

/* Rounds, and those of a match, count from 1: 0 says there is none. */
static void TestStartNumbers(void)
{
    unsigned char m[START_BYTES];

    Wait();
    PutStartOf(m, 0, 0);
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "0 is no round");
    PutStartOf(m, ROUND, 0);
    m[3] = 0;
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "nor one of a match");
    m[3] = 1;
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_WAIT, "1 is");
}

static void TestStartAlone(void)
{
    int local, bots, i;

    for (local = 1; local <= 2; local++) {
        for (bots = 0; bots <= 3; bots++) {
            int humans = 0, robots = 0, want = local + bots;

            Session_Init(ME, "me", 1, 7);
            Session_EnterLobby();
            gC->nlocal = (unsigned char)local;
            gC->bots = (unsigned char)bots;
            gC->ready = 1;
            Session_Tick(++now, 1);
            CHECK_EQ(gC->phase, PHASE_WAIT, "at once");
            for (i = 0; i < 4; i++) {
                humans += gC->a[i].kind == KIND_HUMAN;
                robots += gC->a[i].kind == KIND_BOT;
            }
            if (want < 2) want = 2;
            if (want > 4) want = 4;
            CHECK_EQ(humans, local, "people");
            CHECK_EQ(humans + robots, want, "and bots");
            if (local == 2) CHECK(gC->a[0].localIdx == 0 && gC->a[1].localIdx == 1,
                                  "each with its own keys");
        }
    }
}

/* Whom a START waits for. */
static void TestStartWaits(void)
{
    static const struct { int phase, version, waits; } kOther[] = {
        { PHASE_LOBBY, 0, 0 }, { PHASE_MATCH, 0, 1 }, { PHASE_MATCH, 1, 0 },
        { PHASE_WAIT, 0, 1 }, { PHASE_PLAY, 0, 1 }, { PHASE_SCORE, 0, 1 }, { PHASE_PLAY, 1, 0 },
        { PHASE_OFF, 0, 0 }
    };
    int i, k;

    for (i = 0; i < (int)(sizeof(kOther) / sizeof(kOther[0])); i++) {
        Wait();
        Session_PeerDown(HIM);
        HearLobby(HER, 1, kOther[i].phase, 1);
        if (kOther[i].version) gC->peers[0].version = BT_PROTOCOL_VERSION - 1;
        CHECK_EQ(Session_AtCard(), kOther[i].phase == PHASE_MATCH && !kOther[i].version,
                 "at the winner's card");
        CHECK_EQ(Session_OtherVersion(), kOther[i].version, "another version");
        CHECK_EQ(Session_MatchElsewhere(), kOther[i].waits && kOther[i].phase != PHASE_MATCH,
                 "a match without me");
        gC->ready = 1;
        for (k = 0; k < 100; k++) Session_Tick(++now, 1);
        CHECK_EQ(gC->phase == PHASE_LOBBY, kOther[i].waits, "waits, or does not");
    }
    /* somebody with a lower address leads */
    Wait();
    Session_PeerUp(ME - 1, "low", now);
    HearLobby(ME - 1, 1, PHASE_LOBBY, 1);
    Session_PeerDown(HER);
    Session_PeerDown(HIM);
    gC->ready = 1;
    for (k = 0; k < 100; k++) Tick(1);
    CHECK(!Session_Leader() && Session_LeaderPeer()->ip == ME - 1, "it leads");
    CHECK_EQ(gC->phase, PHASE_LOBBY, "so the START is not mine to send");
}

/* ---- Before the first bomb ---- */

static void TestCount(void)
{
    unsigned char m[START_BYTES];
    int later, i, was, beeps;

    for (later = 0; later <= 1; later++) {
        int step = later ? COUNT_STEP : COUNT_STEP_FIRST;

        Wait();
        PutStartOf(m, ROUND, 0);
        m[3] = (unsigned char)(1 + later);
        Hear(HER, MSG_START, m, START_BYTES);
        CHECK(Last(MSG_READY) && NetWire_GetU16(Last(MSG_READY)->data) == ROUND,
              "I have it");
        CHECK_EQ(Session_Countdown(), 0, "no count yet");
        CHECK_EQ(Session_Awaited(), SLOT_HER, "for her");
        Hear(HER, MSG_READY, m + 1, 2);
        CHECK_EQ(Session_Awaited(), SLOT_HIM, "for him");
        for (i = 0; i < 50; i++) Tick(1);
        CHECK_EQ(Session_Countdown(), 0, "still waiting");
        Hear(HIM, MSG_READY, m + 1, 2);
        CHECK_EQ(Session_Awaited(), -1, "for nobody");
        for (i = was = beeps = 0; gC->phase == PHASE_WAIT && i < 999; i++) {
            Tick(1);
            if (gC->phase != PHASE_WAIT) break;
            CHECK_EQ(Session_Countdown(), 3 - i / step, "three, two, one");
            CHECK_EQ(gC->events >> EV_COUNTDOWN & 1, Session_Countdown() != was,
                     "each heard once");
            was = Session_Countdown();
            gC->events = 0;
        }
        CHECK_EQ(i, 3 * step, "and off");
        CHECK(gC->events & 1 << EV_ROUND_START, "heard");
    }
    /* she never says so: after five seconds it goes on without */
    Wait();
    PutStartOf(m, ROUND, 0);
    Hear(HER, MSG_START, m, START_BYTES);
    Hear(HIM, MSG_READY, m + 1, 2);
    for (i = 0; !Session_Countdown() && i < 999; i++) Tick(1);
    CHECK_EQ(i, READY_TIMEOUT_TICKS, "long enough");
    CHECK_EQ(Session_Awaited(), -1, "nobody is waited for now");
}

/* The fastest first, those alike in the order of the seats. */
static void TestOrder(void)
{
    unsigned char m[START_BYTES];

    Wait();
    PutStartOf(m, ROUND, 0);
    PutSeat(m, 0, ME, KIND_HUMAN, 1);
    PutSeat(m, 1, HER, KIND_HUMAN, 3);
    PutSeat(m, 2, HIM, KIND_HUMAN, 1);
    PutSeat(m, 3, STRANGER, KIND_HUMAN, 2);
    m[13] = 1;                                  /* the first has gone */
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK(gC->nOrder == 4 && gC->order[0] == HER && gC->order[1] == STRANGER &&
          gC->order[2] == ME && gC->order[3] == HIM, "order");
    CHECK_EQ(gC->refIdx, 1, "the referee it names");
    CHECK_EQ(gC->goneMask, 1, "those before it are gone");
}

/* ---- A round in progress ---- */

/* One who comes late is told all: the seats, and how things stand. */
static void TestLateJoiner(void)
{
    const Sent *s;
    const unsigned char *m;
    int i;

    Begin(1);
    gC->a[SLOT_BOT].bombsMax = 0;               /* or it drops one of its own */
    for (i = 0; i < 100; i++) Tick(1);
    MASK_SET(gC->taken, 33);
    Round_Destroy(4, 1);
    Round_Kill(SLOT_HIM);
    gC->a[SLOT_ME].x = gC->a[SLOT_ME].y = 7 * UNIT;
    Round_SetClosed(1);
    gC->a[SLOT_HER].range = 5;
    gC->a[SLOT_HER].bombsMax = 4;
    gC->a[SLOT_HER].speed = 2;
    gC->a[SLOT_HER].kick = 1;
    gC->a[SLOT_HER].shields = 2;
    gC->a[SLOT_HER].broken = 1;
    Round_AddBomb(9, 2, 1, 3, 1);
    gC->scores[SLOT_HIM] = 1;
    gC->a[SLOT_HER].localIdx = 1;
    Session_PeerUp(STRANGER, "new", now);
    HearLobby(STRANGER, 0, PHASE_LOBBY, 1);
    nSent = 0;
    Tick(1);
    CHECK(!Last(MSG_START), "not ready: does not want to");
    HearLobby(STRANGER, 1, PHASE_LOBBY, 1);
    Tick(1);
    CHECK_EQ(Count(MSG_START, STRANGER), 1, "the round's START");
    CHECK_EQ(Count(MSG_SYNC, STRANGER), 1, "and its state");
    s = Last(MSG_START);
    CHECK(NetWire_GetU16(s->data + 1) == ROUND && s->data[3] == 1 && s->data[4] == 3 &&
          s->data[14 + SLOT_HIM] == 1 && NetWire_GetU32(s->data + 8) == 0x01234567UL &&
          NetWire_GetU32(s->data + SEATS_AT + 8) == HER &&
          s->data[SEATS_AT + 12] == 1 && s->data[SEATS_AT + 4] == 0 &&
          s->data[SEATS_AT + 29] == KIND_BOT, "this round's");
    s = Last(MSG_SYNC);
    m = s->data;
    CHECK(NetWire_GetU16(m) == ROUND, "round");
    CHECK(MASK_GET(m + 2, MAP_COLS + 4) && !MASK_GET(m + 2, MAP_COLS + 5), "crates broken");
    CHECK(MASK_GET(m + 2 + MASK_BYTES, 33), "pickups taken");
    m += 2 + 2 * MASK_BYTES + 2 * (MAP_ROWS - 2);
    CHECK_EQ(m[0], 1 << SLOT_HIM, "who is out");
    CHECK(m[1] == 1 && m[2] == 0, "walls, and where they began");
    CHECK_EQ(NetWire_GetU16(m + 3), now - gC->playStart, "the clock");
    m += 5 + 6;
    CHECK(m[0] == 5 && m[1] == 4 && m[2] == 2 && m[3] == 2 && m[4] == 2 && m[5] == 1,
          "powers");
    m += 18;
    CHECK(m[0] == 1 && m[1] == 9 && m[2] == 2 && m[3] == 1 && m[4] == (0x80 | 3) &&
          m[5] == FUSE_TICKS - 2, "the bomb");
    nSent = 0;
    for (i = 0; i < 50; i++) Tick(1);
    CHECK_EQ(Count(MSG_START, STRANGER), 0, "once");
    nSent = 0;
    for (i = 0; i < 2 * SYNC_TICKS; i++) Tick(1);
    CHECK_EQ(Count(MSG_SYNC, 0), 2, "all are told how it stands every two seconds");
    CHECK(Session_IsReferee(), "nothing changed for me");
}

/* The referee goes, by its own word or without one, and the next takes over:
 * the bots, and what everybody has to agree on. */
static void TestTakeOver(void)
{
    unsigned char m[2];
    int i, left;

    for (left = 0; left <= 1; left++) {
        Begin(0);
        CHECK(!Mine(SLOT_BOT), "the bot is hers");
        CHECK_EQ(Session_SeatFree(), 0, "all seats taken");
        if (left) {
            NetWire_PutU16(m, ROUND - 1);
            Hear(HER, MSG_LEAVE, m, 2);
            CHECK(!Session_IsReferee(), "that was another round");
            NetWire_PutU16(m, ROUND);
            Hear(HER, MSG_LEAVE, m, 2);
        } else {
            for (i = 0; i < LIVENESS_TICKS - 1; i++) {
                Hear(HIM, 0xFF, 0, 0);
                Session_Tick(++now, 1);
            }
            CHECK(!Session_IsReferee(), "five seconds");
            Session_Tick(++now, 1);
        }
        CHECK(Session_IsReferee(), "I am next");
        CHECK(Mine(SLOT_BOT) && !Mine(SLOT_HER),
              "the bot is mine now");
        CHECK(Session_SlotLeft(SLOT_HER) && !gC->a[SLOT_HER].alive, "she has left");
        CHECK(!Session_SlotLeft(SLOT_HIM) && !Session_SlotLeft(SLOT_BOT), "nobody else");
        CHECK_EQ(Session_SeatFree(), 1, "her seat is free");
        CHECK(Last(MSG_SYNC) != 0, "everyone hears how I see it");
        /* he is silent too, a while after her */
        for (i = 0; i < LIVENESS_TICKS - 1; i++) Session_Tick(++now, 1);
        CHECK(!Session_SlotLeft(SLOT_HIM), "he gets five seconds of mine");
        Session_Tick(++now, 1);
        Session_Tick(++now, 1);
        CHECK(Session_SlotLeft(SLOT_HIM), "and I may give him up");
    }
    /* one who is not the referee leaves that to the referee */
    Begin(0);
    for (i = 0; i < 2 * LIVENESS_TICKS; i++) {
        Hear(HER, 0xFF, 0, 0);
        Session_Tick(++now, 1);
    }
    CHECK(!Session_SlotLeft(SLOT_HIM), "she would say so");
    NetWire_PutU16(m, ROUND);
    Hear(HER, MSG_LEAVE, m, 2);
    for (i = 0; i < LIVENESS_TICKS - 1; i++) Session_Tick(++now, 1);
    CHECK(!Session_SlotLeft(SLOT_HIM), "five seconds to be heard by me");
    Session_Tick(++now, 1);
    CHECK(Session_SlotLeft(SLOT_HIM), "and no more");
}

/* The connection to somebody breaks. The referee's counts at once, another
 * member's only if I am the referee: all have to agree on who is in. */
static void TestLinkDown(void)
{
    unsigned char m[START_BYTES];
    int i;

    Wait();
    Session_PeerDown(HER);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "nothing to leave");
    Begin(0);
    Session_PeerDown(HIM);
    CHECK(!Session_SlotLeft(SLOT_HIM), "she will say so if he is gone");
    Session_PeerDown(HER);
    CHECK(Session_IsReferee() && Session_SlotLeft(SLOT_HER), "she is");
    Session_PeerDown(HIM);
    CHECK(Session_SlotLeft(SLOT_HIM), "and now I say so");
    /* a member never heard of gets as long as a silent one */
    Wait();
    PutStartOf(m, ROUND, 1);
    PutSeat(m, SLOT_HIM, STRANGER, KIND_HUMAN, 1);
    Hear(HER, MSG_START, m, START_BYTES);
    for (i = 0; i < LIVENESS_TICKS - 1; i++) Tick(1);
    CHECK(!Session_SlotLeft(SLOT_HIM), "may still come");
    Tick(1);
    CHECK(Session_SlotLeft(SLOT_HIM), "never did");
}

/* One of the match who two seconds on is in its lobby never got the START:
 * once more, but not when it has said it has it, and not once it is played. */
static void TestStartAgain(void)
{
    static const struct { int ready, playing, again; } kCase[] = {
        { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 }
    };
    unsigned char m[START_BYTES];
    int i, k;

    for (i = 0; i < 3; i++) {
        Wait();
        PutStartOf(m, ROUND, 1);
        Hear(HER, MSG_START, m, START_BYTES);
        if (kCase[i].ready) Hear(HIM, MSG_READY, m + 1, 2);
        if (kCase[i].playing) gC->phase = PHASE_PLAY;
        HearLobby(HIM, 1, PHASE_LOBBY, 1);
        nSent = 0;
        for (k = 0; k < 2 * LOBBY_SEND_TICKS - 1; k++) Tick(1);
        CHECK_EQ(Count(MSG_START, HIM), 0, "it may be on its way");
        for (k = 0; k < 50; k++) Tick(1);
        CHECK_EQ(Count(MSG_START, HIM), kCase[i].again, "again");
    }
    /* one who comes while the points are shown hears them */
    Begin(1);
    Session_EndRound(SLOT_HIM);
    Session_PeerUp(STRANGER, "new", now);
    HearLobby(STRANGER, 1, PHASE_LOBBY, 1);
    nSent = 0;
    Tick(1);
    CHECK_EQ(Count(MSG_END, STRANGER), 1, "the result");
}

/* The second in line has gone before the first: the third takes over. */
static void TestThirdInLine(void)
{
    unsigned char m[START_BYTES];
    int watching;

    for (watching = 0; watching <= 1; watching++) {
        Wait();
        PutStartOf(m, ROUND, 0);
        PutSeat(m, SLOT_ME, watching ? STRANGER : ME, KIND_HUMAN, 0);
        gC->ready = 1;
        Hear(HER, MSG_START, m, START_BYTES);
        NetWire_PutU16(m, ROUND);
        CHECK_EQ(gC->order[1] == HIM, 1, "he is second");
        Hear(HER, MSG_READY, m, 2);
        CHECK_EQ(Session_Awaited(), watching ? -1 : SLOT_HIM, "for him");
        Hear(HIM, MSG_LEAVE, m, 2);
        CHECK_EQ(Session_Awaited(), -1, "no longer");
        CHECK(!Session_IsReferee() && Session_SlotLeft(SLOT_HIM), "he is gone");
        Hear(HER, MSG_LEAVE, m, 2);
        CHECK_EQ(gC->refIdx, 2, "the third");
        if (!watching) {
            CHECK(Session_IsReferee(), "that is me");
            continue;
        }
        Session_PeerUp(STRANGER, "s", now);
        CHECK_EQ(gC->phase, PHASE_PLAY, "still something to watch");
        Hear(STRANGER, MSG_LEAVE, m, 2);
        CHECK_EQ(gC->phase, PHASE_LOBBY, "a match that is no more");
    }
}

/* The referee says in the round that it is in its lobby: it never got the
 * START or has dropped out, and is not waited for however well it is heard. */
static void TestAbsent(void)
{
    static const struct { int phase, after, round, gone; } kCase[] = {
        { PHASE_LOBBY, LIVENESS_TICKS, PHASE_PLAY, 1 },
        { PHASE_LOBBY, LIVENESS_TICKS - 1, PHASE_PLAY, 0 },
        { PHASE_OFF, LIVENESS_TICKS, PHASE_WAIT, 1 },
        { PHASE_PLAY, LIVENESS_TICKS, PHASE_PLAY, 0 },
        { PHASE_LOBBY, LIVENESS_TICKS, PHASE_SCORE, 0 }
    };
    int i;

    for (i = 0; i < (int)(sizeof(kCase) / sizeof(kCase[0])); i++) {
        Begin(0);
        gC->phase = (unsigned char)kCase[i].round;
        gC->phaseStart = now;
        gC->countAt = kCase[i].round == PHASE_WAIT ? now + 999 : 0;
        now += kCase[i].after;
        Hear(HIM, 0xFF, 0, 0);
        HearLobby(HER, 0, kCase[i].phase, 1);
        Session_Tick(now, 0);
        CHECK_EQ(Session_IsReferee(), kCase[i].gone, "is she given up?");
    }
}

/* The next but one speaks as the referee: only if the one before it has been
 * quiet for two seconds here too. */
static void TestSuspect(void)
{
    unsigned char m[BLAST_HEAD];
    int quiet;

    for (quiet = SUSPECT_TICKS - 1; quiet <= SUSPECT_TICKS; quiet++) {
        Begin(0);
        memset(m, 0, sizeof(m));
        NetWire_PutU16(m, ROUND);
        m[3] = m[4] = 1;
        now += quiet;
        Hear(HIM, MSG_BLAST, m, BLAST_HEAD);
        CHECK_EQ(gC->flameT[1][1] != 0, quiet == SUSPECT_TICKS, "his blast counts");
        CHECK_EQ(gC->refIdx, quiet == SUSPECT_TICKS ? 2 : 0, "and so does he");
    }
}

/* She is heard, but says nothing of the round for fifteen seconds. */
static void TestStalled(void)
{
    int i;

    Begin(0);
    gC->refHeard = now;
    nSent = 0;
    for (i = 0; i < STALL_TICKS - 1; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_PLAY, "may still come");
    Tick(1);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "back to the lobby");
    CHECK_EQ(gC->dropped, 1, "which says why");
    CHECK(Last(MSG_LEAVE) && NetWire_GetU16(Last(MSG_LEAVE)->data) == ROUND,
          "and the others are told");
    /* the points are shown and the next START never comes */
    Begin(0);
    gC->haveResult = 1;
    gC->phase = PHASE_SCORE;
    gC->phaseStart = now;
    for (i = 0; i < SCORE_TICKS + STALL_TICKS - 1; i++) Tick(1);
    CHECK(gC->phase == PHASE_SCORE && gC->round == ROUND, "hers to send, not mine");
    Tick(1);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "back to the lobby");
}

/* ---- After a round ---- */

static void Win(int slot)
{
    int i;

    for (i = 0; i < 4; i++) gC->a[i].alive = (unsigned char)(i == slot);
    for (i = 0; gC->phase == PHASE_PLAY && i < 200; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_SCORE, "over");
}

/* When a match ends: enough points, too many rounds, or nobody to play. */
static void TestMatchOver(void)
{
    static const struct { int best, had, round, left, over; } kCase[] = {
        { 1, 0, 1, 0, 1 }, { 3, 0, 1, 0, 0 }, { 3, 1, 2, 0, 1 },
        { 5, 1, 2, 0, 0 }, { 5, 2, 3, 0, 1 }, { 3, 0, 6, 0, 0 },
        { 3, 0, 7, 0, 1 }, { 5, 0, 1, 2, 0 }, { 5, 0, 1, 3, 1 }
    };
    int i, k;

    for (i = 0; i < (int)(sizeof(kCase) / sizeof(kCase[0])); i++) {
        Begin(1);
        gC->mBestOf = (unsigned char)kCase[i].best;
        gC->scores[SLOT_ME] = (unsigned char)kCase[i].had;
        gC->matchRound = (unsigned char)kCase[i].round;
        for (k = 1; k <= kCase[i].left; k++) gC->a[k].left = 1;
        Win(SLOT_ME);
        CHECK_EQ(gC->scores[SLOT_ME], kCase[i].had + 1, "a point");
        CHECK_EQ(gC->matchOver, kCase[i].over, "the match");
        CHECK_EQ(Last(MSG_END)->data[8], kCase[i].over, "as told");
    }
    CHECK_EQ(gC->phase, PHASE_SCORE, "the points are shown");
    for (i = 0; i < SCORE_TICKS - 1; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_SCORE, "five seconds");
    Tick(1);
    CHECK_EQ(gC->phase, PHASE_MATCH, "then the winner's card");
    for (i = 0; i < MATCH_TICKS - 1; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_MATCH, "fifteen");
    Tick(1);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "then the lobby");
    CHECK_EQ(gC->ready, 0, "for whoever wants another");
}

/* The next round: the points and the match go on, one who left is not seated,
 * one who waited is, and nothing of the last round is left. */
static void TestNextRound(void)
{
    static const Actor kNone;
    unsigned char m[2];
    int i, r, c;

    Begin(1);
    NetWire_PutU16(m, ROUND);
    Hear(HIM, MSG_LEAVE, m, 2);
    Session_PeerUp(STRANGER, "new", now);
    HearLobby(STRANGER, 1, PHASE_LOBBY, 2);
    Tick(1);
    Round_AddBomb(8, 7, 7, 1, 0);
    Round_SlideBomb(9, 6, 6);
    Round_Burn(9, 9);
    Round_Destroy(5, 1);
    Round_SetClosed(3);
    memset(gC->flameT, 9, sizeof(gC->flameT));
    gC->lit = 0x1FFF;
    memset(gC->knocks, 3, 4);
    memset(gC->crates, 3, 4);
    gC->counted = 15;
    for (i = 0; i < 4; i++) {
        Actor *a = &gC->a[i];

        a->range = a->bombsMax = 5;
        a->speed = a->pierce = a->kick = 1;
        a->shields = 3;
        a->broken = 2;
        a->nextBomb = 4;
        a->safeT = 9;
        a->accum = 7;
    }
    Win(SLOT_HER);
    Session_Continue();
    CHECK_EQ(gC->phase, PHASE_SCORE, "Return is taken after a second and a half");
    for (i = 0; i < ROUND_SETTLE_TICKS; i++) Tick(1);
    nSent = 0;
    Session_Continue();
    CHECK_EQ(gC->phase, PHASE_WAIT, "the next");
    CHECK(gC->round == ROUND + 1 && gC->matchRound == 2, "one further");
    CHECK_EQ(gC->scores[SLOT_HER], 1, "her point stays");
    CHECK(gC->a[SLOT_HIM].kind == KIND_HUMAN && gC->a[SLOT_HIM].ip == STRANGER,
          "his seat has gone to the new one");
    CHECK(gC->a[SLOT_BOT].kind == KIND_BOT, "the bot plays on");
    CHECK(gC->haveResult == 0 && gC->winner == WINNER_DRAW && !gC->matchOver, "open");
    CHECK(gC->closed == 0 && gC->lit == 0 && gC->counted == 0 && gC->nBurnt == 0 &&
          gC->lastIn == 0, "nothing burns or has closed");
    CHECK_EQ(Round_LiveBombs(), 0, "no bombs");
    for (r = 0; r < MAP_ROWS; r++)
        for (c = 0; c < MAP_COLS; c++)
            CHECK(!gC->bombGrid[r][c] && !gC->flameT[r][c] && !gC->crumbleT[r][c] &&
                  !MASK_GET(gC->taken, r * MAP_COLS + c) &&
                  Map_HasBlock(c, r) == (gC->map.tiles[r][c] == TILE_BLOCK),
                  "the map is new");
    for (i = 0; i < 4; i++) {
        const Actor *a = &gC->a[i];

        CHECK(!gC->knocks[i] && !gC->crates[i], "nothing counted");
        CHECK(a->alive && !a->left && a->range == 1 && a->bombsMax == 1 &&
              a->speed == 0 && a->pierce == 0 && a->kick == 0 && a->shields == 0 &&
              a->broken == 0 && a->nextBomb == 0 && a->safeT == kNone.safeT &&
              a->deathT == 0 && a->accum == 0 && !a->walks, "all start alike");
        CHECK(a->x == TileMap_GetSpawnCol((short)i) * UNIT && a->tx == a->x &&
              a->y == TileMap_GetSpawnRow((short)i) * UNIT && a->ty == a->y,
              "from a corner");
        CHECK_EQ(gC->bombs[9].ahead, 0, "news of old bombs is forgotten");
    }
}

/* At my card, from its first whole picture at `seen` on, with her START for
 * the next round come at `at`, both in ticks after the round. */
static void AtMyCard(int seen, int at)
{
    unsigned char m[START_BYTES];

    Begin(0);
    memset(m, 0, sizeof(m));
    NetWire_PutU16(m, ROUND);
    m[3] = SLOT_HER;
    Hear(HER, MSG_END, m, END_BYTES);
    CHECK_EQ(gC->phase, PHASE_SCORE, "the result");
    while (now - gC->phaseStart < at) {
        Tick(1);
        if (now - gC->phaseStart == seen) Session_CardSeen(now);
    }
    PutStartOf(m, ROUND + 1, 0);
    nSent = 0;
    Hear(HER, MSG_START, m, START_BYTES);
}

/* A slow machine had its card up late.  The START by the clock waits until it
 * is read, one by Return does not; anything more of a round ends the waiting,
 * and so do Return here and leaving. */
static void TestCardRead(void)
{
    unsigned char m[2], pos[8];
    int i;

    AtMyCard(100, 300);
    CHECK_EQ(gC->round, ROUND + 1, "a quick machine goes on by the clock");
    AtMyCard(200, 230);
    CHECK_EQ(gC->round, ROUND + 1, "at her Return");

    AtMyCard(200, 300);
    CHECK_EQ(Count(MSG_READY, 0), 0, "nobody begins without me");
    for (i = 0; i < 69; i++) Tick(1);
    CHECK(gC->round == ROUND && gC->phase == PHASE_SCORE, "it is read");
    Tick(1);
    CHECK(gC->round == ROUND + 1 && gC->phase == PHASE_WAIT, "for nearly three seconds");
    CHECK_EQ(Count(MSG_READY, 0), 1, "and I am ready");

    AtMyCard(500, 520);
    for (i = 0; i < 20; i++) Tick(1);
    CHECK_EQ(gC->round, ROUND + 1, "the others do not wait for ever");

    AtMyCard(200, 300);
    memset(pos, 0, sizeof(pos));
    NetWire_PutU16(pos, ROUND + 1);
    Hear(HER, MSG_POS, pos, sizeof(pos));
    CHECK_EQ(gC->round, ROUND, "where she stands can wait");
    Session_Continue();
    CHECK_EQ(gC->round, ROUND + 1, "my own Return");

    AtMyCard(200, 300);
    NetWire_PutU16(m, ROUND + 1);
    Hear(HIM, MSG_LEAVE, m, 2);
    CHECK_EQ(gC->round, ROUND + 1, "he has left the next round");
    CHECK(gC->a[SLOT_HIM].left, "and that is not lost on me");

    AtMyCard(200, 300);
    Session_PeerDown(HER);
    CHECK_EQ(gC->round, ROUND + 1, "she is gone: the round is there for who is next");

    AtMyCard(200, 300);
    Session_LeaveMatch();
    CHECK(gC->phase == PHASE_LOBBY && NetWire_GetU16(Last(MSG_LEAVE)->data) ==
          ROUND + 1, "I leave the round they are in");
}

/* All maps in turn, and the counts of the rounds added up for the cards. */
static void TestThroughMatch(void)
{
    unsigned char m[START_BYTES];
    const Sent *s;
    int round, i;

    Wait();
    PutStartOf(m, ROUND, 1);
    m[4] = 5;
    m[50] = MAP_ALL;
    gC->tally.matchKnocks[1] = 7;               /* of the match before */
    Hear(HER, MSG_START, m, START_BYTES);
    for (round = 1; round <= 4; round++) {
        CHECK(gC->matchRound == round && gC->mMap == (round - 1) % MAP_COUNT &&
              gC->mMapSet == MAP_ALL, "the next map");
        gC->phase = PHASE_PLAY;
        gC->playStart = now;
        gC->knocks[1] = 2;
        gC->crates[2] = 100;
        Win(round & 1 ? SLOT_ME : SLOT_HIM);
        s = Last(MSG_END);
        CHECK(s && s->len == END_BYTES && s->data[TALLY_AT + 1] == 2 &&
              s->data[TALLY_AT + 4 + 2] == 100 &&
              s->data[TALLY_AT + 8 + 1] == 2 * round &&
              NetWire_GetU16(s->data + TALLY_AT + 12 + 4) == 100 * round,
              "this round's and the match's");
        for (i = 0; i < ROUND_SETTLE_TICKS; i++) Tick(1);
        Session_Continue();
    }
}

/* Who sits in the next round when it is full or nobody is left. */
static void TestNextSeats(void)
{
    unsigned char m[2];
    int i;

    /* a new one takes the bot's seat; she, back in her lobby, keeps hers */
    Begin(1);
    Session_PeerUp(STRANGER, "new", now);
    HearLobby(STRANGER, 1, 0x80 | PHASE_PLAY, 2);
    HearLobby(HER, 1, PHASE_LOBBY, 2);
    Win(SLOT_HER);
    for (i = 0; i < ROUND_SETTLE_TICKS; i++) Tick(1);
    Session_Continue();
    CHECK(gC->a[SLOT_BOT].kind == KIND_HUMAN && gC->a[SLOT_BOT].ip == STRANGER,
          "the bot makes room");
    CHECK(gC->a[SLOT_HER].ip == HER && gC->a[SLOT_HIM].ip == HIM &&
          gC->a[SLOT_ME].ip == ME, "the others stay");

    /* gone after the round: only the membership knows, and the match ends */
    Begin(1);
    gC->a[SLOT_BOT].kind = KIND_NONE;
    Win(SLOT_ME);
    CHECK_EQ(Session_SlotLeft(SLOT_HER), 0, "still here");
    NetWire_PutU16(m, ROUND);
    Hear(HER, MSG_LEAVE, m, 2);
    CHECK(Session_SlotLeft(SLOT_HER) && !Session_SlotLeft(SLOT_HIM), "she has left");
    Hear(HIM, MSG_LEAVE, m, 2);
    CHECK_EQ(gC->matchOver, 0, "there would be another round");
    for (i = 0; i < ROUND_SETTLE_TICKS; i++) Tick(1);
    nSent = 0;
    Session_Continue();
    CHECK(gC->phase == PHASE_SCORE && gC->matchOver, "but nobody is left");
    CHECK(Last(MSG_END) && Last(MSG_END)->data[8] == 1, "whoever watches is told");

    /* the referee goes while the points are shown: they are told of again */
    Begin(0);
    gC->haveResult = 1;
    gC->phase = PHASE_SCORE;
    gC->scores[SLOT_HIM] = 2;
    nSent = 0;
    Hear(HER, MSG_LEAVE, m, 2);
    CHECK(Last(MSG_END) && Last(MSG_END)->data[4 + SLOT_HIM] == 2, "by the next");
}

/* ---- Who is told where the players are ---- */

static void Walk(int ticks)
{
    nSent = 0;
    gC->inDx[0] = 1;
    while (ticks-- > 0) Tick(1);
    gC->inDx[0] = 0;
}

static void TestPositions(void)
{
    const Sent *s;
    int i;

    Begin(0);
    HearLobby(HER, 1, PHASE_PLAY, 1);
    HearLobby(HIM, 1, PHASE_PLAY, 1);
    for (i = 0; i < 40; i++) Tick(1);
    nSent = 0;
    for (i = 0; i < 4 * POS_BEAT_TICKS; i++) Tick(1);
    CHECK_EQ(Count(MSG_POS, HER), 4, "standing: twice a second");
    Walk(1 + POS_TURN_TICKS);
    CHECK_EQ(Count(MSG_POS, HER), 1, "setting off: soon");
    s = Last(MSG_POS);
    CHECK(s->len == 8 && NetWire_GetU16(s->data) == ROUND && s->data[2] == SLOT_ME &&
          s->data[3] == (DIR_RIGHT | POS_WALKS) &&
          NetWire_GetU16(s->data + 4) > UNIT && NetWire_GetU16(s->data + 6) == UNIT,
          "all of it");
    CHECK_EQ(Count(MSG_POS, HIM), 1, "to him as well");

    /* from or to a slow Mac: seldom, and by way of the referee */
    Begin(0);
    gC->myClass = 0;
    HearLobby(HER, 1, PHASE_PLAY, 1);
    HearLobby(HIM, 1, PHASE_PLAY, 1);
    for (i = 0; i < 100; i++) Tick(1);
    Walk(12);
    CHECK_EQ(Count(MSG_POS, HIM), 0, "she passes it on");
    CHECK(Count(MSG_POS, HER) <= 2 && Count(MSG_POS, HER) >= 1, "to her not often");
    /* she is silent: then he is told by me */
    nSent = 0;
    for (i = 0; i < SUSPECT_TICKS - 1; i++) {
        Hear(HIM, 0xFF, 0, 0);
        Session_Tick(++now, 1);
    }
    CHECK_EQ(Count(MSG_POS, HIM), 0, "she may only be slow");
    Hear(HIM, 0xFF, 0, 0);
    Session_Tick(++now, 1);
    CHECK_EQ(Count(MSG_POS, HIM), 1, "two seconds");

    /* and the referee does pass it on, between two of which one is slow */
    Begin(1);
    HearLobby(HER, 1, PHASE_PLAY, 0);
    HearLobby(HIM, 1, PHASE_PLAY, 1);
    nSent = 0;
    for (i = 0; i < 40; i++) Tick(1);
    for (i = 0; i < nSent; i++) {
        if (sent[i].type != MSG_POS) continue;
        CHECK_EQ(sent[i].len, sent[i].to == HER ? 2 + 3 * 6 : 2 + 2 * 6,
                 "her: him, me and the bot; him: me and the bot");
    }
    CHECK(Count(MSG_POS, HER) > 0 && Count(MSG_POS, HIM) > 0, "both hear");
}

/* The referee of a match that I leave is no referee in the lobby. */
static void TestNoReferee(void)
{
    Begin(1);
    Session_LeaveMatch();
    CHECK(!Session_IsReferee() && !Mine(SLOT_BOT), "nothing is mine");
}

/* A START names me: I leave for the menu, and then say that I am gone. */
static void TestLeaving(void)
{
    unsigned char m[START_BYTES];

    Begin(0);
    nSent = 0;
    Session_LeaveMatch();
    CHECK(Count(MSG_LEAVE, 0) == 1 && gC->phase == PHASE_LOBBY && !gC->ready, "out");
    CHECK(!Mine(SLOT_ME), "no seat is mine in the lobby");
    PutStartOf(m, ROUND + 1, 0);
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "she had not heard it yet");
    CHECK(Count(MSG_LEAVE, 0) == 2 &&
          NetWire_GetU16(Last(MSG_LEAVE)->data) == ROUND + 1, "once more");
    gC->ready = 1;
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_WAIT, "but if I want to again");
    nSent = 0;
    Session_Quit();
    CHECK_EQ(gC->phase, PHASE_OFF, "to the menu");
    CHECK_EQ(Count(MSG_LEAVE, 0), 1, "out of the match first");
    PutStartOf(m, ROUND + 9, 0);
    nSent = 0;
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_OFF, "stays there");
    CHECK_EQ(Count(MSG_LEAVE, 0), 1, "and says so");
    Wait();
    gC->ready = 1;
    nSent = 0;
    Session_LeaveMatch();
    CHECK(gC->ready == 1 && nSent == 0, "no match to leave");
    Session_Quit();
    CHECK(gC->ready == 0 && Last(MSG_LOBBY) &&
          Last(MSG_LOBBY)->data[5] == PHASE_OFF, "all see me go");
}

/* A taunt: seen on every machine once, as often as every two seconds, and
 * nothing else about the round changes. */
static void TestTaunt(void)
{
    unsigned char m[8];
    const Sent *s;
    int i;

    Begin(1);
    gC->events = 0;
    Session_Taunt(1);
    CHECK(!gC->events, "no second player here");
    Session_Taunt(0);
    CHECK(Session_Taunting(SLOT_ME) && !Session_Taunting(SLOT_HER), "I do");
    CHECK_EQ(gC->events, 1 << EV_TAUNT, "heard");
    nSent = 0;
    Tick(1);
    Tick(POS_TURN_TICKS);
    s = Last(MSG_POS);
    CHECK(s && s->data[2] == SLOT_ME && (s->data[3] & POS_TAUNT), "told soon");
    gC->events = 0;
    for (i = POS_TURN_TICKS + 1; i < TAUNT_TICKS; i++) Tick(1);
    CHECK(!Session_Taunting(SLOT_ME), "over");
    Session_Taunt(0);
    CHECK(!Session_Taunting(SLOT_ME) && !(gC->events & 1 << EV_TAUNT),
          "not yet again");
    nSent = 0;
    Tick(POS_BEAT_TICKS);
    CHECK(!(Last(MSG_POS)->data[3] & POS_TAUNT), "nor told");
    Tick(TAUNT_WAIT);
    Session_Taunt(0);
    CHECK(Session_Taunting(SLOT_ME), "again");

    NetWire_PutU16(m, ROUND);
    m[2] = SLOT_HER;
    m[3] = DIR_LEFT | POS_WALKS | POS_TAUNT;
    NetWire_PutU16(m + 4, (unsigned short)gC->a[SLOT_HER].x);
    NetWire_PutU16(m + 6, (unsigned short)gC->a[SLOT_HER].y);
    gC->events = 0;
    Hear(HER, MSG_POS, m, 8);
    CHECK(Session_Taunting(SLOT_HER) && gC->events == 1 << EV_TAUNT, "hers");
    CHECK(gC->a[SLOT_HER].facing == DIR_LEFT && gC->a[SLOT_HER].walks, "and more");
    gC->events = 0;
    Hear(HER, MSG_POS, m, 8);
    CHECK(!gC->events, "one, however often it is told");
    Round_Kill(SLOT_HIM);
    m[2] = SLOT_HIM;
    m[3] = POS_SPARK | POS_TAUNT;
    NetWire_PutU16(m + 4, 7 * UNIT);
    Hear(HIM, MSG_POS, m, 8);
    CHECK(Session_Taunting(SLOT_HIM) && gC->spark[SLOT_HIM].to == 7 * UNIT,
          "a spark too");
    gC->phase = PHASE_LOBBY;
    gC->a[SLOT_ME].tauntAt = 0;
    Session_Taunt(0);
    gC->phase = PHASE_PLAY;
    CHECK(!Session_Taunting(SLOT_ME), "in a round only");
}

static int Plays(int slot)
{
    unsigned char mine[MAX_PLAYERS];

    Session_Mine(mine);
    return mine[slot];
}

/* ---- With a server: a referee that has no seat ---- */

#define SERVER STRANGER

/* The server is seen: it says it runs the match and whether it is full, and
 * no Mac starts one beside it. */
static void TestServerSeen(void)
{
    int i;

    Wait();
    HearLobby(HER, 1, PHASE_LOBBY, 1);
    HearLobby(HIM, 1, PHASE_LOBBY, 1);
    HearLobby(SERVER, 0, PHASE_LOBBY, CLASS_SERVER);
    gC->ready = 1;
    nSent = 0;
    for (i = 0; i < 3 * LOBBY_SEND_TICKS; i++) Tick(1);
    CHECK(!Last(MSG_START), "the server's to start");
    CHECK(gC->serverHere && !gC->serverFull, "it is here");
    HearLobby(SERVER, LOBBY_FULL, PHASE_LOBBY, CLASS_SERVER);
    Tick(1);
    CHECK_EQ(gC->serverFull, 2, "no place for me, and one before me");
    Session_PeerDown(SERVER);
    Tick(1);
    CHECK(!gC->serverHere && !gC->serverFull, "gone");
}

/* Its START: it is the referee and seats those the message names. A spark
 * asks it for a crate, and when it goes the next Mac referees. */
static void TestServerRound(void)
{
    unsigned char m[START_BYTES];

    Wait();
    HearLobby(SERVER, 0, PHASE_LOBBY, CLASS_SERVER);
    PutStartOf(m, ROUND, 1);
    m[13] = START_NOSEAT;
    Hear(SERVER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_WAIT, "taken");
    CHECK(!Session_IsReferee() && gC->order[0] == SERVER && gC->refIdx == 0,
          "the server referees");
    CHECK(!Plays(SLOT_BOT), "the robot is its");
    CHECK(Plays(SLOT_ME), "my seat is mine");
    Session_PeerDown(SERVER);
    CHECK(Session_IsReferee() && Plays(SLOT_BOT),
          "I am the fastest left");
}

/* This machine is the server, with two Macs waiting. */
static void Serve(void)
{
    int i;

    now = 10000;
    nSent = 0;
    Session_Init(ME, "Server", CLASS_SERVER, 7);
    Session_PeerUp(HER, "her", now);
    Session_PeerUp(HIM, "him", now);
    Session_EnterLobby();
    HearLobby(HER, 1, PHASE_LOBBY, 2);
    HearLobby(HIM, 1, PHASE_LOBBY, 1);
    for (i = 0; i < 1000 && !Last(MSG_START); i++) Tick(1);
}

/* One Mac in the lobby is never ready: it starts without her, a time after
 * enough others are, and everybody can see when. */
static void TestServerIdle(void)
{
    const Sent *s;
    int i, wait = 0;

    now = 10000;
    nSent = 0;
    Session_Init(ME, "Server", CLASS_SERVER, 7);
    Session_PeerUp(HER, "her", now);
    Session_PeerUp(HIM, "him", now);
    Session_EnterLobby();
    for (i = 0; i < 2 * START_IDLE_TICKS; i++) {
        if (i % 60 == 0) HearLobby(HER, 0, PHASE_LOBBY, 2);
        if (i % 60 == 0) HearLobby(HIM, 0, PHASE_LOBBY, 1);
        Tick(1);
    }
    CHECK(!Last(MSG_START) && !Session_StartsIn(), "nobody is ready");
    HearLobby(HIM, 1, PHASE_LOBBY, 1);
    nSent = 0;
    Tick(1);
    s = Last(MSG_LOBBY);
    CHECK(s && s->data[1] == 20 << LOBBY_SECS_SHIFT, "it tells the time left");
    HearLobby(HIM, 0, PHASE_LOBBY, 1);
    Tick(1);
    CHECK(!Session_StartsIn(), "he thinks better of it");
    HearLobby(HIM, 1, PHASE_LOBBY, 1);
    for (; !Last(MSG_START) && wait < 5000; wait++) {
        if (wait % 60 == 0) HearLobby(HER, 0, PHASE_LOBBY, 2);
        if (wait % 60 == 0) HearLobby(HIM, 1, PHASE_LOBBY, 1);
        nSent = 0;
        Tick(1);
    }
    CHECK_EQ(wait, START_IDLE_TICKS + 1, "from the start again");
    s = Last(MSG_START);
    for (i = 0; s && i < MAX_PLAYERS; i++)
        CHECK(NetWire_GetU32(s->data + SEATS_AT + i * 8) != HER, "no seat");
}

/* The same with no server: two that are ready are enough, and where the
 * leader is the idle one the next starts it, by the leader's choices. */
static void TestLeaderIdle(void)
{
    unsigned long idle = ME - 1;
    unsigned char m[LOBBY_LEN];
    const Sent *s;
    int i;

    Wait();
    Session_PeerUp(idle, "low", now);
    gC->bestOf = 3;
    gC->ready = 1;
    memset(m, 0, sizeof(m));
    m[0] = BT_PROTOCOL_VERSION;
    m[3] = m[4] = 1;
    m[5] = PHASE_LOBBY;
    m[7] = 5;
    nSent = 0;
    for (i = 0; i < 2 * START_IDLE_TICKS; i++) {
        if (i % 60 == 0) Hear(idle, MSG_LOBBY, m, LOBBY_LEN);
        if (i % 60 == 0) HearLobby(HER, 0, PHASE_LOBBY, 1);
        if (i % 60 == 0) HearLobby(HIM, 0, PHASE_LOBBY, 1);
        Tick(1);
        if (nSent > 50) nSent = 0;
    }
    CHECK(gC->phase == PHASE_LOBBY && !gC->idleAt, "one alone waits");
    for (i = 0; i < 2 * START_IDLE_TICKS && gC->phase == PHASE_LOBBY; i++) {
        if (i % 60 == 0) Hear(idle, MSG_LOBBY, m, LOBBY_LEN);
        if (i % 60 == 0) HearLobby(HER, 0, PHASE_LOBBY, 1);
        if (i % 60 == 0) HearLobby(HIM, 1, PHASE_LOBBY, 1);
        nSent = 0;
        Tick(1);
        if (i == 600) CHECK_EQ(Session_StartsIn(), 10, "half of the time");
    }
    CHECK_EQ(i, START_IDLE_TICKS + 1, "two do not");
    s = Last(MSG_START);
    CHECK(s && s->data[4] == 5, "by the leader's choices");
    CHECK(!Session_StartsIn(), "the count is over");
    Wait();
    HearLobby(HIM, 1 | 20 << LOBBY_SECS_SHIFT, PHASE_LOBBY, 1);
    for (i = 0; i < 61; i++) Tick(1);
    CHECK_EQ(Session_StartsIn(), 19, "another's count is seen, and goes on");
    CHECK(gC->peers[1].ready, "and he is ready");
    Session_PeerDown(HIM);
    CHECK(!Session_StartsIn(), "it goes with him");
}

/* It starts nothing for nobody, and robots only bring the seats taken up to
 * the number it was given. When all were ready and one no longer is, the whole
 * time runs. */
static void TestServerSeats(void)
{
    const Sent *s;
    int i, robots = 0;

    now = 10000;
    nSent = 0;
    Session_Init(ME, "Server", CLASS_SERVER, 7);
    Session_EnterLobby();
    CHECK(Session_Alone(), "no other machine");
    for (i = 0; i < 1000; i++) Tick(1);
    CHECK(gC->phase == PHASE_LOBBY, "nobody is there");
    Serve();
    s = Last(MSG_START);
    for (i = 0; s && i < MAX_PLAYERS; i++)
        robots += s->data[SEATS_AT + i * 8 + 5] == KIND_BOT;
    CHECK_EQ(robots, 2, "with two players two robots");
    CHECK(!Session_Alone(), "nor is it alone");
    Session_Init(ME, "Server", CLASS_SERVER, 7);
    gC->bots = 3;
    nSent = 0;
    Session_PeerUp(HER, "her", now);
    Session_PeerUp(HIM, "him", now);
    Session_EnterLobby();
    HearLobby(HER, 1, PHASE_LOBBY, 2);
    HearLobby(HIM, 1, PHASE_LOBBY, 1);
    Tick(1);
    HearLobby(HER, 0, PHASE_LOBBY, 2);
    Tick(1);
    CHECK_EQ(Session_StartsIn(), 20, "she needs a moment more");
    HearLobby(HER, 1, PHASE_LOBBY, 2);
    for (i = 0; i < 1000 && !Last(MSG_START); i++) Tick(1);
    s = Last(MSG_START);
    for (robots = i = 0; s && i < MAX_PLAYERS; i++)
        robots += s->data[SEATS_AT + i * 8 + 5] == KIND_BOT;
    CHECK_EQ(robots, 1, "up to three");
}

/* One player tells the server that its address is that of another, who comes
 * after: he is let in all the same. */
static void TestServerAddress(void)
{
    unsigned char m[LOBBY_LEN];
    int i, in = 0;

    now = 10000;
    Session_Init(ME, "Server", CLASS_SERVER, 7);
    Session_PeerUp(HER, "her", now);
    Session_EnterLobby();
    memset(m, 0, sizeof(m));
    m[0] = BT_PROTOCOL_VERSION;
    m[3] = 1;
    m[5] = PHASE_LOBBY;
    NetWire_PutU32(m + 10, HIM);
    Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
    Session_PeerUp(HIM, "him", now);
    for (i = 0; i < MAX_PEERS; i++)
        in += gC->peers[i].used && gC->peers[i].ip == HIM;
    CHECK_EQ(in, 1, "he is in");
}

static void TestServes(void)
{
    const Sent *s;
    unsigned char m[2], ask[5];
    int i, slot, humans = 0;

    Serve();
    s = Last(MSG_START);
    CHECK(s && s->data[13] == START_NOSEAT, "it takes no seat and referees");
    if (!s) return;
    for (i = 0; i < MAX_PLAYERS; i++) {
        CHECK(NetWire_GetU32(s->data + SEATS_AT + i * 8) != ME, "no seat");
        humans += s->data[SEATS_AT + i * 8 + 5] == KIND_HUMAN;
    }
    CHECK_EQ(humans, 2, "both are seated");
    CHECK(Session_IsReferee(), "with no seat");
    m[0] = s->data[1];
    m[1] = s->data[2];
    Hear(HER, MSG_READY, m, 2);
    Hear(HIM, MSG_READY, m, 2);
    for (i = 0; i < 1000 && gC->phase == PHASE_WAIT; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_PLAY, "played");
    TileMap_Load(0, 0);
    for (slot = 0; slot < MAX_PLAYERS && gC->a[slot].ip != HER; slot++) {}
    if (slot == MAX_PLAYERS) return;
    gC->a[slot].alive = 0;
    gC->spark[slot].cool = 0;
    gC->map.tiles[1][5] = TILE_FLOOR;
    NetWire_PutU16(ask, gC->round);
    ask[2] = (unsigned char)slot;
    ask[3] = MAP_COLS + 5;
    ask[4] = SHOVE_ASK;
    nSent = 0;
    Hear(HER, MSG_SHOVE, ask, 5);
    s = Last(MSG_SHOVE);
    CHECK(s && s->data[2] == slot && s->data[3] == MAP_COLS + 5 &&
          s->data[4] == SHOVE_COMES, "a spark gets its crate from it");
}

/* One at the server's machine, and nobody left to play: the match is over. */
static void TestServerEmptied(void)
{
    Serve();
    Session_PeerDown(HER);
    Session_PeerDown(HIM);
    Tick(1);
    CHECK_EQ(gC->phase, PHASE_LOBBY, "back to waiting");
}

/* Without an address of its own a computer says so, and still plays. */
static void TestNoNetwork(void)
{
    Session_Init(0, "me", 1, 7);
    CHECK(gC->noNet && gC->myIp != 0, "no network here");
    Session_Init(ME, "me", 1, 7);
    CHECK(!gC->noNet && gC->myIp == ME, "there is one");
}

int main(void)
{
    TestNoNetwork();
    TestTaunt();
    TestTeamSeats();
    TestLobbySent();
    TestPeers();
    TestStartSent();
    TestMineAndHers();
    TestStartNumbers();
    TestStartAlone();
    TestStartWaits();
    TestCount();
    TestOrder();
    TestLateJoiner();
    TestTakeOver();
    TestLinkDown();
    TestStartAgain();
    TestThirdInLine();
    TestAbsent();
    TestSuspect();
    TestStalled();
    TestMatchOver();
    TestNextRound();
    TestCardRead();
    TestThroughMatch();
    TestNextSeats();
    TestPositions();
    TestNoReferee();
    TestLeaving();
    TestServerSeen();
    TestServerRound();
    TestServerIdle();
    TestLeaderIdle();
    TestServerSeats();
    TestServerAddress();
    TestServes();
    TestServerEmptied();
    return TEST_RESULT();
}
