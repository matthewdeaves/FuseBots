/*
 * test_edge.c -- What comes from outside: a message counts only from one who
 * may say it, in its round, whole, and with every number in range. One that
 * does not changes nothing at all in the round.
 */
#include "one_machine.h"

/* The round as it stands, without who is about and when they were last heard */
static void Picture(Core *c)
{
    memcpy(c, gC, sizeof(*c));
    memset(c->peers, 0, sizeof(c->peers));
    c->peerEnd = 0;
    c->now = c->refHeard = 0;
}

static int Changes(unsigned long from, int type, const unsigned char *m, int len)
{
    static Core was, is;

    Picture(&was);
    Hear(from, type, m, len);
    Picture(&is);
    return memcmp(&was, &is, sizeof(was)) != 0;
}

/* ---- A SYNC as the layout in session.c has it ---- */

#define TAKEN_AT  (2 + MASK_BYTES)
#define LAID_AT  (2 + 2 * MASK_BYTES)
#define DEAD_AT   (LAID_AT + 2 * (MAP_ROWS - 2))
#define POWERS_AT (DEAD_AT + 5)
#define COUNT_AT  (POWERS_AT + 4 * 6)
#define BOMBS_AT  (COUNT_AT + 1)

/* What the referee knows, as it stands at the start of a round */
static void PutSync(unsigned char *m)
{
    int i;

    memset(m, 0, MSG_MAXLEN);
    NetWire_PutU16(m, ROUND);
    for (i = 1; i <= MAP_ROWS - 2; i++)
        NetWire_PutU16(m + LAID_AT + 2 * (i - 1), gC->laid[i]);
    NetWire_PutU16(m + DEAD_AT + 3, (unsigned short)(now - gC->playStart));
    for (i = 0; i < MAX_PLAYERS; i++)
        m[POWERS_AT + 6 * i] = m[POWERS_AT + 6 * i + 1] = 1;
}

/* ---- Messages of a round ---- */

typedef struct {
    unsigned char at;
    unsigned short value;
} Spoil;                    /* this byte wrong: the message must not count */

typedef struct {
    const char *what;
    int referee;            /* am I? */
    int phase;              /* it counts up to this one */
    unsigned long from;     /* who says it */
    int type, len;
    unsigned char body[24]; /* after the round's number */
    Spoil bad[8];           /* ends at 0 */
} Said;

/* Tiles: 2,1 is floor, 5,1 a crate, 4,2 a pillar. */
static const Said kSaid[] = {
    { "POS", 0, PHASE_SCORE, HER, MSG_POS, 8, { SLOT_HER, 2, 5, 0, 1, 0 },
      { { 2, SLOT_ME }, { 2, SLOT_BOT + 1 }, { 2, 255 }, { 4, 15 }, { 6, 13 },
        { 4, 255 }, { 6, 255 } } },
    { "BOMB", 0, PHASE_PLAY, HER, MSG_BOMB, 8, { 9, SLOT_HER, 2, 1, 1, 0 },
      { { 2, 32 }, { 2, 16 }, { 3, SLOT_ME }, { 4, 15 }, { 5, 13 }, { 4, 0 },
        { 4, 5 } } },
    { "BLAST", 0, PHASE_MATCH, HER, MSG_BLAST, 11, { 9, 2, 1, 1 },
      { { 2, 32 }, { 3, 15 }, { 4, 13 }, { 5, 4 }, { 10, 1 } } },
    { "KICK", 1, PHASE_PLAY, HER, MSG_KICK, 6, { SLOT_HER, 7, 7, DIR_LEFT },
      { { 2, SLOT_ME }, { 2, SLOT_HIM }, { 2, SLOT_BOT + 1 }, { 3, 15 },
        { 4, 13 }, { 5, 0 }, { 5, 5 }, { 3, 6 } } },
    { "CLAIM", 1, PHASE_PLAY, HER, MSG_CLAIM, 5, { SLOT_HER, 0, 0 },
      { { 2, SLOT_ME }, { 2, SLOT_HIM }, { 2, SLOT_BOT + 1 }, { 3, 15 },
        { 4, 13 }, { 3, 1 } } },
    { "GRANT", 0, PHASE_MATCH, HER, MSG_GRANT, 6, { SLOT_HIM, 2, 1, 1 },
      { { 2, 4 }, { 3, 15 }, { 4, 13 } } },
    { "KILLED", 0, PHASE_MATCH, HIM, MSG_KILLED, 5, { SLOT_HIM, SLOT_HER },
      { { 2, SLOT_ME }, { 2, SLOT_BOT }, { 2, 4 } } },
    { "HIT", 0, PHASE_SCORE, HIM, MSG_HIT, 4, { SLOT_HIM, 1 },
      { { 2, SLOT_ME }, { 2, 4 } } },
    { "SLIDE", 0, PHASE_PLAY, HER, MSG_SLIDE, 5, { 1, 2, 1 },
      { { 2, 32 }, { 3, 15 }, { 4, 13 } } },
    { "END", 0, PHASE_MATCH, HER, MSG_END, END_BYTES, { 0, SLOT_HIM, 0, 0, 1 },
      { { 2, 5 } } }
};

static void Stand(int slot, int col, int row)
{
    gC->a[slot].tx = (short)(col * UNIT);
    gC->a[slot].ty = (short)(row * UNIT);
}

/* HIM, when nobody hears HER any more, who was the referee: so long as she is
 * heard, his word on the round is none (test_split.c). */
static void HearHim(int type, const unsigned char *m, int len)
{
    gC->peers[0].lastHeard = now - SUSPECT_TICKS;
    Hear(HIM, type, m, len);
}

/* The case's message: a CLAIM's tile is found first. */
static void Make(const Said *s, unsigned char *m)
{
    int c, r;

    Begin(s->referee);
    memset(m, 0, 64);
    NetWire_PutU16(m, ROUND);
    memcpy(m + 2, s->body, sizeof(s->body));
    if (s->type == MSG_KICK) {
        gC->map.tiles[7][6] = gC->map.tiles[7][7] = TILE_FLOOR;
        gC->a[SLOT_HER].kick = gC->a[SLOT_HIM].kick = gC->a[SLOT_ME].kick = 1;
        Round_AddBomb(8, 7, 7, 1, 0);
        Stand(SLOT_HER, 7, 7);
    }
    if (s->type != MSG_CLAIM) return;
    for (r = 1; r < MAP_ROWS; r++) {
        for (c = 1; c < MAP_COLS; c++) {
            if (!Map_HasBlock(c, r)) continue;
            Round_Destroy(c, r);
            if (Round_Powerup(c, r) == PW_NONE) continue;
            m[3] = (unsigned char)c;
            m[4] = (unsigned char)r;
            Stand(SLOT_HER, c, r);
            return;
        }
    }
}

/* Who is not the referee grants nothing, and moves no bomb. */
static void TestNotReferee(void)
{
    unsigned char m[64];
    int i;

    for (i = 0; i < (int)(sizeof(kSaid) / sizeof(kSaid[0])); i++) {
        Said s = kSaid[i];

        if (!s.referee) continue;
        s.referee = 0;
        Make(&s, m);
        CHECK(!Changes(s.from, s.type, m, s.len), s.what);
    }
}

static void TestSaid(void)
{
    unsigned char m[MSG_MAXLEN];
    int i, k, phase;

    for (i = 0; i < (int)(sizeof(kSaid) / sizeof(kSaid[0])); i++) {
        const Said *s = &kSaid[i];

        for (k = 0; k < 8 && s->bad[k].at; k++) {
            Make(s, m);
            m[s->bad[k].at] = (unsigned char)s->bad[k].value;
            CHECK(!Changes(s->from, s->type, m, s->len), s->what);
        }
        Make(s, m);
        CHECK(!Changes(s->from, s->type, m, s->len - 1), "one byte short");
        CHECK(!Changes(STRANGER, s->type, m, s->len), "from outside the match");
        CHECK(!Changes(ME, s->type, m, s->len), "from myself");
        if (s->type != MSG_END)     /* that may be passed on: see OnEnd */
            CHECK(!Changes(s->from == HER ? HIM : HER, s->type, m, s->len),
                  "from one who may not say it");
        m[1]++;
        CHECK(!Changes(s->from, s->type, m, s->len), "another round");
        m[1]--;
        for (phase = PHASE_PLAY; phase <= PHASE_MATCH; phase++) {
            Make(s, m);
            gC->phase = (unsigned char)phase;
            CHECK_EQ(Changes(s->from, s->type, m, s->len), phase <= s->phase,
                     s->what);
        }
        /* and nothing from one whose machine has left */
        Make(s, m);
        m[62] = m[0];
        m[63] = m[1];
        if (s->from == HIM) {
            Hear(HIM, MSG_LEAVE, m + 62, 2);
            CHECK(!Changes(HIM, s->type, m, s->len), "it has left");
        }
    }
}

/* The furthest tile still counts, the first beyond it does not. */
static void TestLimits(void)
{
    unsigned char m[8];
    static const unsigned char kPos[8] = { ROUND >> 8, ROUND & 255, SLOT_HER,
                                           3 | POS_WALKS, MAP_COLS - 2, 0,
                                           MAP_ROWS - 2, 0 };

    Begin(0);
    memcpy(m, kPos, 8);
    Hear(HER, MSG_POS, m, 8);
    CHECK_EQ(gC->a[SLOT_HER].tx, (MAP_COLS - 2) * UNIT, "x");
    CHECK_EQ(gC->a[SLOT_HER].ty, (MAP_ROWS - 2) * UNIT, "y");
    CHECK_EQ(gC->a[SLOT_HER].facing, 3, "which way");
    CHECK_EQ(gC->a[SLOT_HER].walks, 1, "walking");
    m[4] = 9;
    m[5] = 1;
    m[3] = 7;                       /* no such way: the old one stays */
    Hear(HER, MSG_POS, m, 8);
    CHECK_EQ(gC->a[SLOT_HER].tx, 9 * UNIT + 1, "x");
    CHECK_EQ(gC->a[SLOT_HER].facing, 3, "still that way");
    CHECK_EQ(gC->a[SLOT_HER].walks, 0, "standing");
    m[4] = MAP_COLS - 2;
    CHECK(!Changes(HER, MSG_POS, m, 8), "a unit onto the right rim");
    m[4] = 0;
    m[5] = 255;
    CHECK(!Changes(HER, MSG_POS, m, 8), "a unit onto the left one");
    m[4] = 9;
    m[5] = 1;
    m[6] = 0;
    CHECK(!Changes(HER, MSG_POS, m, 8), "the top one: it would walk off it");
    m[6] = MAP_ROWS - 2;
    m[7] = 1;
    CHECK(!Changes(HER, MSG_POS, m, 8), "and the bottom one");
    m[7] = 0;
    /* said to stand in the rim, it goes along with its walk, but not off the
     * field */
    gC->a[SLOT_HER].x = 0;
    gC->a[SLOT_HER].tx = 8;
    gC->a[SLOT_HER].facing = DIR_LEFT;
    gC->a[SLOT_HER].walks = 1;
    Tick(1);
    CHECK_EQ(gC->a[SLOT_HER].tx, 0, "no farther than its edge");
    CHECK(gC->a[SLOT_HER].x >= 0, "nor is it shown there");
    m[4] = 5;
    m[2] = SLOT_HIM;
    Hear(HER, MSG_POS, m, 8);
    CHECK_EQ(gC->a[SLOT_HIM].tx, 5 * UNIT + 1, "the referee tells of anyone");
    m[2] = SLOT_HER;
    CHECK(!Changes(HIM, MSG_POS, m, 8), "nobody else does");
    gC->a[SLOT_HER].alive = 0;
    CHECK(!Changes(HER, MSG_POS, m, 8), "one who is out stays where it was");
}

/* A bomb that is known is not put down again. */
static void TestBombOnce(void)
{
    static const unsigned char kBomb[8] = { ROUND >> 8, ROUND & 255, 8, SLOT_HER,
                                            2, 1, 9, 1 };
    unsigned char m[13];

    Begin(0);
    Hear(HER, MSG_BOMB, kBomb, 8);
    CHECK_EQ(gC->bombs[8].range, RANGE_MAX, "no blast goes further");
    CHECK_EQ(gC->bombs[8].pierce, 1, "piercing");
    CHECK_EQ(gC->bombs[8].fuse, FUSE_TICKS, "the whole fuse");
    CHECK_EQ(gC->bombGrid[1][2], 1, "on its tile");
    gC->bombs[8].fuse = 9;
    CHECK(!Changes(HER, MSG_BOMB, kBomb, 8), "the second copy");
    memcpy(m, kBomb, 8);
    m[2] = MAX_BOMBS;
    m[3] = MAX_BOMBS / BOMBS_PER_SLOT;
    CHECK(!Changes(HER, MSG_BOMB, m, 8), "of a player there is not");
    /* a pickup it burns: none beyond the map */
    memset(m, 0, sizeof(m));
    NetWire_PutU16(m, ROUND);
    m[3] = 2;
    m[4] = 1;
    m[10] = 2;
    m[11] = MAP_CELLS - 1;
    m[12] = MAP_CELLS;
    Hear(HER, MSG_BLAST, m, 13);
    CHECK(MASK_GET(gC->taken, MAP_CELLS - 1), "the last tile");
    CHECK(!MASK_GET(gC->taken, MAP_CELLS), "and none after it");
}

/* The referee takes a kick, a claim or a bomb only from one who can be there
 * by now: five tiles off in any direction, and no more. */
static void TestNear(void)
{
    static const signed char kOff[][3] = {      /* tiles off, near enough? */
        { 5, 0, 1 }, { -5, 0, 1 }, { 0, 5, 1 }, { 0, -5, 1 },
        { 6, 0, 0 }, { -6, 0, 0 }, { 0, 6, 0 }, { 0, -6, 0 }
    };
    unsigned char m[64], kick[6];
    int i, near;

    for (i = 0; i < 8; i++) {
        near = kOff[i][2];
        Make(&kSaid[3], m);
        CHECK_EQ(kSaid[3].type, MSG_KICK, "the case of the kick");
        memcpy(kick, m, 6);
        Stand(SLOT_HER, 7 + kOff[i][0], 6 + kOff[i][1]);
        Round_RemoveBomb(8);
        Round_AddBomb(8, 7, 6, 1, 0);
        gC->map.tiles[6][7] = gC->map.tiles[6][6] = TILE_FLOOR;
        kick[4] = 6;
        CHECK_EQ(Changes(HER, MSG_KICK, kick, 6), near, "a kick");

        Begin(1);
        gC->map.tiles[6][7] = TILE_FLOOR;
        Stand(SLOT_HER, 7 + kOff[i][0], 6 + kOff[i][1]);
        NetWire_PutU16(m, ROUND);
        m[2] = 8;
        m[3] = SLOT_HER;
        m[4] = 7;
        m[5] = 6;
        m[6] = 1;
        m[7] = 0;
        Hear(HER, MSG_BOMB, m, 8);
        CHECK_EQ(gC->bombs[8].on, near, "a bomb");

        CHECK_EQ(kSaid[4].type, MSG_CLAIM, "the case of the claim");
        Make(&kSaid[4], m);
        Stand(SLOT_HER, m[3] + kOff[i][0], m[4] + kOff[i][1]);
        CHECK_EQ(Changes(HER, MSG_CLAIM, m, 5), near, "a claim");
    }
}

/* One bomb at a time is all she may have down.  A referee who has only just
 * taken over may not know yet that the last one blew up, and lets it pass. */
static void TestOneTooMany(void)
{
    unsigned char m[8];
    int late;

    for (late = 0; late < 4; late++) {
        Begin(1);
        gC->map.tiles[1][2] = gC->map.tiles[1][3] = TILE_FLOOR;
        Stand(SLOT_HER, 2, 1);
        Round_AddBomb(8, 2, 1, 1, 0);
        gC->refIdx = (unsigned char)(late > 0);
        gC->order[0] = late ? HER : ME;
        gC->order[1] = late ? ME : HER;
        gC->refSince = now - (late == 1 ? 0 : late == 2 ? LIVENESS_TICKS - 1
                                                       : LIVENESS_TICKS);
        memset(m, 0, sizeof(m));
        NetWire_PutU16(m, ROUND);
        m[2] = 9;
        m[3] = SLOT_HER;
        m[4] = 3;
        m[5] = m[6] = 1;
        CHECK(Session_IsReferee(), "I am the referee");
        Hear(HER, MSG_BOMB, m, 8);
        CHECK_EQ(gC->bombs[9].on, late == 1 || late == 2, "only just then");
    }
}

/* The referee's word that a bomb blew up overtakes its owner's that it was
 * laid: it is not laid again.  The referee's own bombs come in order. */
static void TestBlownFirst(void)
{
    static const unsigned char kOwner[2] = { SLOT_HIM, SLOT_HER };
    unsigned char m[13];
    int i;

    for (i = 0; i < 2; i++) {
        const unsigned long ip = i ? HER : HIM;
        const int id = kOwner[i] * BOMBS_PER_SLOT;

        Begin(0);
        gC->map.tiles[1][2] = TILE_FLOOR;
        memset(m, 0, sizeof(m));
        NetWire_PutU16(m, ROUND);
        m[2] = (unsigned char)id;
        m[3] = 2;
        m[4] = 1;
        Hear(HER, MSG_BLAST, m, 11);
        m[3] = kOwner[i];
        m[4] = 2;
        m[5] = m[6] = 1;
        m[7] = 0;
        Hear(ip, MSG_BOMB, m, 8);
        CHECK_EQ(gC->bombs[id].on, i, "his word comes late, hers is new");
        Hear(ip, MSG_BOMB, m, 8);
        CHECK_EQ(gC->bombs[id].on, 1, "only once: the next is another");
    }
}

/* The first result stands, unless an earlier referee gave another; its own
 * referee may still call the match off. */
static void TestResult(void)
{
    unsigned char m[END_BYTES];

    Begin(0);
    memset(m, 0, sizeof(m));
    NetWire_PutU16(m, ROUND);
    m[2] = 1;
    m[3] = SLOT_HIM;
    m[4 + SLOT_HIM] = 1;
    MASK_SET(m + 9, MAP_COLS + 5);
    m[34] = 1 << SLOT_HER;
    HearHim(MSG_END, m, END_BYTES);
    CHECK_EQ(gC->phase, PHASE_SCORE, "the round is over");
    CHECK_EQ(gC->winner, SLOT_HIM, "he has won");
    CHECK_EQ(gC->scores[SLOT_HIM], 1, "his point");
    CHECK_EQ(gC->matchOver, 0, "the match goes on");
    CHECK(!gC->a[SLOT_HER].alive, "she is out");
    CHECK_EQ(gC->map.tiles[1][5], TILE_FLOOR, "the crate broke");
    m[3] = SLOT_ME;
    CHECK(!Changes(HIM, MSG_END, m, END_BYTES), "one result a referee");
    m[2] = 2;
    m[8] = 1;
    CHECK(!Changes(HIM, MSG_END, m, END_BYTES), "a later referee's is too late");
    m[2] = 1;
    HearHim(MSG_END, m, END_BYTES);
    CHECK_EQ(gC->matchOver, 1, "called off");
    CHECK_EQ(gC->winner, SLOT_HIM, "he has still won");
    m[2] = 0;
    m[3] = 4;
    Hear(HER, MSG_END, m, END_BYTES);
    CHECK_EQ(gC->winner, WINNER_DRAW, "the first referee's: nobody has");
}

/* What the cards show: any byte may come, none may point outside a table. */
static void TestTallied(void)
{
    static const struct { int sent, why, rival; } kWhy[] = {
        { 0, WHY_NONE, 0 }, { 0x30 | WHY_LOT, WHY_LOT, 3 },
        { 0x40 | (WHY_LOT + 1), WHY_NONE, 0 }, { 0xFF, WHY_NONE, 3 }
    };
    unsigned char m[END_BYTES];
    const Tally *t = &gC->tally;
    int i;

    for (i = 0; i < 4; i++) {
        Begin(0);
        memset(m, 0, sizeof(m));
        NetWire_PutU16(m, ROUND);
        m[TALLY_AT + 1] = 2;                    /* knocks, crates */
        m[TALLY_AT + 4 + 2] = 30;
        m[TALLY_AT + 8 + 3] = 4;                /* and of the match */
        NetWire_PutU16(m + TALLY_AT + 12 + 2, 300);
        m[TALLY_AT + 20] = (unsigned char)kWhy[i].sent;
        m[TALLY_AT + 21] = 9;
        CHECK(!Changes(HER, MSG_END, m, END_BYTES - 1), "one byte short");
        Hear(HER, MSG_END, m, END_BYTES);
        CHECK(t->knocks[1] == 2 && t->crates[2] == 30 && t->matchKnocks[3] == 4 &&
              t->matchCrates[1] == 300 && t->than == 9, "the counts");
        CHECK_EQ(t->why, kWhy[i].why, "why");
        CHECK_EQ(t->rival, kWhy[i].rival, "than whom");
    }
}

/* ---- START ---- */

static void TestStart(void)
{
    static const Spoil kBad[] = {
        { 0, BT_PROTOCOL_VERSION - 1 }, { 0, BT_PROTOCOL_VERSION + 1 },                /* protocol */
        { 4, 0 }, { 4, 2 }, { 4, 4 }, { 4, 7 },     /* best of */
        { 5, 1 }, { 5, MAP_COUNT }, { 5, 255 },     /* map, and not its sum */
        { 6, 0 }, { 7, 0 },                 /* the sum */
        { 12, 3 }, { 13, 4 },               /* bots' level, referee */
        { 50, MAP_ALL + 1 }, { 50, 255 },   /* the map chosen */
        { SEATS_AT + 5, 3 }, { SEATS_AT + 5, 255 }, /* what sits there */
        { SEATS_AT + 29, 3 }
    };
    unsigned char m[START_BYTES];
    int i, best;

    for (i = 0; i < (int)(sizeof(kBad) / sizeof(kBad[0])); i++) {
        Wait();
        PutStartOf(m, ROUND, 0);
        m[kBad[i].at] = (unsigned char)kBad[i].value;
        CHECK(!Changes(HER, MSG_START, m, START_BYTES), "a START that is wrong");
    }
    Wait();
    PutStartOf(m, ROUND, 0);
    m[5] = MAP_COUNT;
    m[6] = m[7] = 0;
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "no such map, nor its sum");
    PutStartOf(m, ROUND, 0);
    CHECK(!Changes(HER, MSG_START, m, START_BYTES - 1), "one byte short");
    PutSeat(m, SLOT_HIM, 0, KIND_HUMAN, 1);
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "a player with no machine");
    PutStartOf(m, ROUND, 0);
    for (i = 1; i < 4; i++) PutSeat(m, i, 0, KIND_NONE, 0);
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "one alone");
    for (i = 0; i < 4; i++) PutSeat(m, i, 0, KIND_BOT, 0);
    gC->ready = 1;
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "bots alone");

    for (best = 1; best <= 5; best += 2) {
        Wait();
        PutStartOf(m, ROUND, 0);
        m[4] = (unsigned char)best;
        m[12] = 2;
        m[13] = 3;                      /* more than there are: the first */
        PutSeat(m, SLOT_HER, 0, KIND_NONE, 0);
        PutSeat(m, SLOT_HIM, 0, KIND_NONE, 0);
        CHECK(Changes(HER, MSG_START, m, START_BYTES), "one and a bot");
        CHECK_EQ(gC->mBestOf, best, "best of");
        CHECK_EQ(gC->mBotLevel, 2, "level");
        CHECK_EQ(gC->refIdx, 0, "referee");
        CHECK_EQ(gC->nOrder, 1, "machines");
    }
}

/* Whichever seat is mine, I am in without having said I am ready. */
static void TestAnySeat(void)
{
    unsigned char m[START_BYTES];
    int seat;

    for (seat = 0; seat < MAX_PLAYERS; seat++) {
        Wait();
        PutStartOf(m, ROUND, 0);
        PutSeat(m, SLOT_ME, STRANGER, KIND_HUMAN, 1);
        PutSeat(m, seat, ME, KIND_HUMAN, 1);
        Hear(HER, MSG_START, m, START_BYTES);
        CHECK(gC->phase == PHASE_WAIT && Mine(seat), "mine");
    }
}

/* Not ready and with no seat I stay out; ready, I watch. */
static void TestStartWithoutMe(void)
{
    unsigned char m[MSG_MAXLEN];

    Wait();
    PutStartOf(m, ROUND, 0);
    PutSeat(m, SLOT_ME, STRANGER, KIND_HUMAN, 1);
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "none of my business");
    gC->ready = 1;
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK_EQ(gC->phase, PHASE_PLAY, "I see it played");
    CHECK_EQ(gC->watching, 1, "and only watch");
    CHECK(!Mine(SLOT_ME), "no seat is mine");
    CHECK_EQ(now - gC->playStart, SUDDEN_DEATH_TICKS, "the clock is unknown");
    PutSync(m);
    m[POWERS_AT + 6 + 4] = m[POWERS_AT + 6 + 5] = 1;
    gC->events = 0;
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->a[SLOT_HER].broken, 1, "I catch up");
    CHECK_EQ(gC->events, 0, "without a sound");
    Session_Quit();
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "not from the menu");
}

/* In a round only a newer one counts, and only the referee's. */
static void TestNextStart(void)
{
    unsigned char m[START_BYTES];

    Begin(0);
    PutStartOf(m, ROUND, 0);
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "the same once more");
    PutStartOf(m, ROUND - 1, 0);
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "an older one");
    PutStartOf(m, ROUND + 1, 0);
    CHECK(!Changes(HIM, MSG_START, m, START_BYTES), "not from him");
    CHECK(Changes(HER, MSG_START, m, START_BYTES), "the next");
    CHECK_EQ(gC->round, ROUND + 1, "round");
}

/* Two led at once, neither having heard the other: all take the START of the
 * lower address, whichever comes first, until the round is played. */
static void TestTwoStarts(void)
{
    static const struct { int round, first, played, takes; } kSecond[] = {
        { ROUND, 1, 0, 1 }, { ROUND + 3, 1, 0, 1 }, { ROUND - 1, 1, 0, 1 },
        { ROUND, 2, 0, 0 }, { ROUND, 1, 1, 0 }
    };
    unsigned char m[START_BYTES];
    int i;

    for (i = 0; i < (int)(sizeof(kSecond) / sizeof(kSecond[0])); i++) {
        Wait();
        PutStartOf(m, ROUND, 0);
        m[3] = (unsigned char)kSecond[i].first;
        Hear(HIM, MSG_START, m, START_BYTES);
        if (kSecond[i].played) gC->phase = PHASE_PLAY;
        PutStartOf(m, ROUND, 0);
        NetWire_PutU32(m + 8, 0x7777UL);
        CHECK(!Changes(HIM, MSG_START, m, START_BYTES), "his own again");
        NetWire_PutU16(m + 1, (unsigned short)kSecond[i].round);
        Hear(HER, MSG_START, m, START_BYTES);
        CHECK_EQ(gC->seed == 0x7777UL, kSecond[i].takes, "hers");
        NetWire_PutU32(m + 8, 0x8888UL);
        Hear(HIM, MSG_START, m, START_BYTES);
        CHECK(gC->seed != 0x8888UL, "and then no higher one's");
    }
}

/* ---- LOBBY ---- */

static void TestLobby(void)
{
    static const struct { unsigned char at, sent, kept; } kField[] = {
        { 1, 0, 0 }, { 1, 1, 1 }, { 1, 201, 1 },        /* ready */
        { 2, 3, 3 }, { 2, 4, 0 }, { 2, 255, 3 },        /* colour */
        { 3, 0, 1 }, { 3, 1, 1 }, { 3, 2, 2 }, { 3, 3, 1 },     /* players */
        { 4, 3, 3 }, { 5, PHASE_LOBBY, PHASE_LOBBY },
        { 6, MAP_ALL, MAP_ALL }, { 6, MAP_ALL + 1, 0 }, { 6, 255, 3 },        /* map */
        { 7, 1, 1 }, { 7, 3, 3 }, { 7, 5, 5 }, { 7, 0, 3 }, { 7, 4, 3 },
        { 8, 3, 3 }, { 8, 4, 3 }, { 9, 2, 2 }, { 9, 3, 2 }      /* bots */
    };
    unsigned char m[LOBBY_LEN];
    int i;

    for (i = 0; i < (int)(sizeof(kField) / sizeof(kField[0])); i++) {
        const Peer *p = &gC->peers[0];
        int kept;

        Wait();
        memset(m, 0, sizeof(m));
        m[0] = BT_PROTOCOL_VERSION;
        m[kField[i].at] = kField[i].sent;
        Hear(HER, MSG_LOBBY, m, LOBBY_LEN - 1);
        CHECK_EQ(p->lobbyAt, 0, "one byte short");
        Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
        CHECK_EQ(p->lobbyAt, now, "heard");
        switch (kField[i].at) {
        case 1:  kept = p->ready;    break;
        case 2:  kept = p->colour;   break;
        case 3:  kept = p->nlocal;   break;
        case 4:  kept = p->cls;      break;
        case 5:  kept = p->phase;    break;
        case 6:  kept = p->mapId;    break;
        case 7:  kept = p->bestOf;   break;
        case 8:  kept = p->bots;     break;
        default: kept = p->botLevel; break;
        }
        CHECK_EQ(kept, kField[i].kept, "a choice in range");
    }
    Wait();
    m[0] = BT_PROTOCOL_VERSION + 1;
    m[1] = 1;
    Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
    CHECK(Session_OtherVersion(), "another version is told of");
    CHECK_EQ(gC->peers[0].ready, 0, "and nothing else taken from it");
    m[0] = BT_PROTOCOL_VERSION;
    NetWire_PutU16(m + 14, 40000U);
    Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
    CHECK_EQ(gC->highRound, 0, "a number half way round is an old one");
    NetWire_PutU16(m + 14, 700);
    Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
    NetWire_PutU16(m + 14, 699);
    Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
    CHECK_EQ(gC->highRound, 700, "the highest round heard of");
    Hear(HIM, 1, 0, 0);
    CHECK(gC->peers[1].lobbyAt == now && gC->peers[1].version == 0,
          "a machine with protocol 6 or older");
    /* in a match my address stays what the seats say */
    Begin(0);
    memset(m, 0, sizeof(m));
    m[0] = BT_PROTOCOL_VERSION;
    NetWire_PutU32(m + 10, STRANGER);
    Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
    CHECK(gC->myIp == ME, "mine");
}

/* ---- Words, and head starts ---- */

/* What HER machine's LOBBY says of its last word and its head starts. */
static void HearLobby(int said, int head)
{
    unsigned char m[LOBBY_LEN];

    memset(m, 0, sizeof(m));
    m[0] = BT_PROTOCOL_VERSION;
    m[3] = (unsigned char)(2 | head << 2);
    m[5] = PHASE_LOBBY;
    m[17] = (unsigned char)said;
    Hear(HER, MSG_LOBBY, m, LOBBY_LEN);
}

static void TestWords(void)
{
    int i, n;

    Wait();
    CHECK(strcmp(Peer_NameAt(HER), "her") == 0, "she has a name");
    Session_PeerUp(STRANGER, GAME_NAME, now);
    CHECK(Peer_NameAt(STRANGER) == 0, "the game's own tells nothing");
    HearLobby(1 << 3 | 4, 0);
    CHECK_EQ(Session_Said(HER), 0, "said before we met");
    HearLobby(1 << 3 | 4, 0);
    CHECK_EQ(Session_Said(HER), 0, "and again");
    gC->events = 0;
    HearLobby(2 << 3 | 4, 0);
    CHECK_EQ(Session_Said(HER), 4, "a word");
    CHECK(gC->events & (1 << EV_SAY), "heard");
    HearLobby(3 << 3 | 5, 0);
    CHECK_EQ(Session_Said(HER), 4, "not two at once");
    Tick(SAY_SHOWN);
    CHECK_EQ(Session_Said(HER), 0, "it goes");
    HearLobby(4 << 3 | 7, 0);
    CHECK_EQ(Session_Said(HER), 0, "no such word");
    HearLobby(5 << 3, 0);
    CHECK_EQ(Session_Said(HER), 0, "nor this");
    HearLobby(6 << 3 | 1, 0);
    CHECK_EQ(Session_Said(HER), 1, "the next");

    CHECK(!Session_Say(0) && !Session_Say(SAY_WORDS + 1), "mine neither");
    CHECK_EQ(Session_Said(ME), 0, "none yet");
    for (i = n = 0; i < 4 * SAY_WAIT; i++) {
        n += Session_Say(2);
        Tick(1);
    }
    CHECK_EQ(n, 4, "one in three seconds");
    CHECK_EQ(Session_Said(ME), 2, "mine");
    CHECK_EQ(Last(MSG_LOBBY)->data[17], 4 << 3 | 2, "told, with their number");
    for (i = 0; i < 40; i++) {      /* the count goes round, and none is 0 */
        Tick(SAY_WAIT);
        CHECK(Session_Say(1) && gC->said, "said");
    }
}

/* Each has the head start he chose, everybody sees it, and none other. */
static void TestHeadStart(void)
{
    Seat s[MAX_PLAYERS];
    unsigned char m[START_BYTES];

    Wait();
    gC->head = 1;
    HearLobby(0, 2 << 2);
    Session_LobbySeats(s);
    CHECK(s[0].ip == ME && s[0].head == 1, "mine");
    gC->head = 2 | 1 << 2;
    nSent = 0;
    Session_Changed();
    Tick(LOBBY_SEND_TICKS);
    CHECK(Last(MSG_LOBBY) && Last(MSG_LOBBY)->data[3] >> 2 == (2 | 1 << 2),
          "and told, both");
    CHECK(s[1].ip == HER && s[1].head == 0, "her first player has none");
    CHECK(s[2].ip == HER && s[2].head == 2, "her second has more");
    HearLobby(0, 3 | 3 << 2);
    CHECK_EQ(gC->peers[0].head, 0, "no such head start");
    HearLobby(0, 1 | 3 << 2);
    CHECK_EQ(gC->peers[0].head, 1, "her second's is none, her first's stands");
    PutStartOf(m, ROUND, 0);
    m[SEATS_AT + 4] = 2 << 1;
    m[SEATS_AT + 8 + 4] = 1 << 1;
    Hear(HER, MSG_START, m, START_BYTES);
    CHECK(gC->a[0].range == 2 && gC->a[0].bombsMax == 2, "both");
    CHECK(gC->a[1].range == 2 && gC->a[1].bombsMax == 1, "the longer blast");
    CHECK(gC->a[2].range == 1 && gC->a[2].bombsMax == 1, "none");
    m[SEATS_AT + 4] = 3 << 1;
    NetWire_PutU16(m + 1, ROUND + 1);
    CHECK(!Changes(HER, MSG_START, m, START_BYTES), "none beyond");
}

/* ---- SYNC ---- */

static void TestSync(void)
{
    unsigned short tiles;
    static const unsigned char kFull[6] = { RANGE_MAX, BOMBS_MAX, SPEED_MAX, 3, 1, 0 };
    static const unsigned char kMore[6] = { RANGE_MAX + 1, BOMBS_MAX + 1,
                                            SPEED_MAX + 1, 4, 0, 0 };
    unsigned char m[MSG_MAXLEN];
    const Actor *a = &gC->a[SLOT_HER];
    int i;

    Begin(0);
    PutSync(m);
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK(!Changes(HER, MSG_SYNC, m, BOMBS_AT), "what I know already");
    m[2] = m[TAKEN_AT] = 255;
    CHECK(!Changes(HER, MSG_SYNC, m, BOMBS_AT - 1), "one byte short");
    m[COUNT_AT] = 1;
    CHECK(!Changes(HER, MSG_SYNC, m, BOMBS_AT + 4), "less than it says");
    m[COUNT_AT] = MAX_BOMBS + 1;
    CHECK(!Changes(HER, MSG_SYNC, m, MSG_MAXLEN), "more bombs than there are");

    PutSync(m);
    memcpy(m + POWERS_AT + 6, kFull, 6);
    m[COUNT_AT] = 3;
    m[BOMBS_AT] = MAX_BOMBS;                /* no such bomb: the next counts */
    m[BOMBS_AT + 1] = 3;
    m[BOMBS_AT + 2] = 1;
    m[BOMBS_AT + 5] = 9;
    m[BOMBS_AT + 6] = 2;
    m[BOMBS_AT + 7] = 1;
    m[BOMBS_AT + 8] = 0x80 | 4;
    m[BOMBS_AT + 9] = 33;
    m[BOMBS_AT + 10] = 10;
    m[BOMBS_AT + 11] = 15;                  /* no such tile */
    m[BOMBS_AT + 12] = 1;
    Hear(HER, MSG_SYNC, m, BOMBS_AT + 15);
    CHECK(a->range == RANGE_MAX && a->bombsMax == BOMBS_MAX &&
          a->speed == SPEED_MAX && a->pierce == 1 && a->kick == 1 &&
          a->shields == 1 && Round_HasShield(SLOT_HER), "all the powers");
    CHECK(gC->bombs[9].on && gC->bombs[9].col == 2 && gC->bombs[9].row == 1 &&
          gC->bombs[9].range == 4 && gC->bombs[9].pierce == 1 &&
          gC->bombs[9].fuse == 33, "the bomb");
    CHECK_EQ(Round_LiveBombs(), 1, "and no other");
    CHECK(gC->bombGrid[1][3] == 0 && gC->bombs[10].fuse == 0, "nor a trace of one");

    /* she knows where a bomb slid to, but none lies in a wall */
    m[BOMBS_AT + 6] = 3;
    Hear(HER, MSG_SYNC, m, BOMBS_AT + 15);
    CHECK_EQ(gC->bombs[9].col, 3, "there");
    m[BOMBS_AT + 6] = 0;
    Hear(HER, MSG_SYNC, m, BOMBS_AT + 15);
    CHECK_EQ(gC->bombs[9].col, 3, "still there");
    /* what somebody took is taken, whoever says so */
    MASK_SET(m + TAKEN_AT, 20);
    Hear(HER, MSG_SYNC, m, BOMBS_AT + 15);
    memset(m + TAKEN_AT, 0, MASK_BYTES);
    MASK_SET(m + TAKEN_AT, 21);
    HearHim(MSG_SYNC, m, BOMBS_AT + 15);
    CHECK(MASK_GET(gC->taken, 20) && MASK_GET(gC->taken, 21), "both");
    /* but the referee can say that it was not, and then it is drawn again */
    tiles = gC->tileSeq;
    Hear(HER, MSG_SYNC, m, BOMBS_AT + 15);
    CHECK(!MASK_GET(gC->taken, 20) && MASK_GET(gC->taken, 21), "one is back");
    CHECK(gC->tileSeq != tiles, "and the floor is listed anew");
    MASK_SET(m + TAKEN_AT, 20);
    Hear(HER, MSG_SYNC, m, BOMBS_AT + 15);

    /* another member's word only adds, and says nothing of bombs */
    PutSync(m);
    gC->peers[0].lastHeard = now - SUSPECT_TICKS;
    CHECK(!Changes(HIM, MSG_SYNC, m, BOMBS_AT), "his takes nothing back");
    memcpy(m + POWERS_AT + 6, kMore, 6);
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK(a->range == 1 && a->bombsMax == 1 && a->speed == 0 && !a->pierce &&
          !a->kick && a->shields == 0, "more than there can be is none");
    CHECK_EQ(gC->bombs[9].on, 0, "an old bomb she does not know is gone");
    Round_AddBomb(9, 2, 1, 1, 0);
    gC->bombs[9].fuse = FUSE_TICKS - 119;
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->bombs[9].on, 1, "a new one may be on its way to her");
    gC->bombs[9].fuse--;
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->bombs[9].on, 0, "for two seconds");

    /* crates: hers is the truth, his only adds */
    PutSync(m);
    MASK_SET(m + 2, MAP_COLS + 4);
    HearHim(MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->map.tiles[1][4], TILE_FLOOR, "broken");
    PutSync(m);
    HearHim(MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->map.tiles[1][4], TILE_FLOOR, "he may not know it yet");
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->map.tiles[1][4], TILE_BLOCK, "she would");
    CHECK_EQ(gC->crumbleT[1][4], 0, "whole again");

    /* walls of sudden death, one more than there are, and who is out */
    PutSync(m);
    m[DEAD_AT + 1] = 3;
    m[DEAD_AT + 2] = 0;
    m[DEAD_AT] = 1 << SLOT_HIM;
    gC->events = 0;
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->closed, 3, "three walls");
    CHECK(gC->map.tiles[1][3] == TILE_WALL && gC->map.tiles[1][4] == TILE_BLOCK,
          "where they belong");
    CHECK(gC->events & 1 << EV_HURRY, "the alarm");
    CHECK(!gC->a[SLOT_HIM].alive && gC->a[SLOT_HER].alive, "out");
    m[DEAD_AT + 1] = 0xFF;
    m[DEAD_AT + 2] = 1;
    Hear(HER, MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(gC->closed, Map_CloseCount(), "never more than there are");
    CHECK_EQ(gC->closeFrom, 0, "the first word on where they began stands");
    for (i = 0; i < MAP_COLS; i++) CHECK(Round_Solid(i, 6), "all closed");
}

/* I decided the round, but he still held to another referee and refused it. With
 * his SYNC he shows that he plays on; he gets the result again, and he alone. */
static void TestResultAgain(void)
{
    unsigned char m[MSG_MAXLEN];

    Begin(1);
    PutSync(m);
    nSent = 0;
    HearHim(MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(Count(MSG_END, HIM), 0, "there is no result yet");
    Session_EndRound(SLOT_HIM);
    nSent = 0;
    HearHim(MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(Count(MSG_END, HIM), 1, "the result again");
    CHECK_EQ(Count(MSG_END, HER) + Count(MSG_END, 0), 0, "to nobody else");
    Begin(0);
    gC->haveResult = 1;
    nSent = 0;
    HearHim(MSG_SYNC, m, BOMBS_AT);
    CHECK_EQ(Count(MSG_END, HIM), 0, "from the referee only");
}

/* A clock half a second out is put right, less is left alone. */
static void TestClock(void)
{
    unsigned char m[MSG_MAXLEN];
    int off;

    for (off = -31; off <= 31; off++) {
        long was;

        if (off > -30 && off < 30) continue;
        Begin(0);
        while (now - gC->playStart < 100) Tick(1);
        was = gC->playStart;
        PutSync(m);
        NetWire_PutU16(m + DEAD_AT + 3, (unsigned short)(100 + off));
        HearHim(MSG_SYNC, m, BOMBS_AT);
        CHECK(gC->playStart == was, "only the referee's clock counts");
        Hear(HER, MSG_SYNC, m, BOMBS_AT);
        CHECK(gC->playStart == (off == 31 || off == -31 ? was - off : was),
              "the round's clock");
    }
    NetWire_PutU16(m + DEAD_AT + 3, 0xFFFF);
    CHECK(!Changes(HER, MSG_SYNC, m, BOMBS_AT), "she does not say");
}

int main(void)
{
    TestSaid();
    TestNotReferee();
    TestLimits();
    TestBombOnce();
    TestNear();
    TestOneTooMany();
    TestBlownFirst();
    TestResult();
    TestTallied();
    TestStart();
    TestAnySeat();
    TestStartWithoutMe();
    TestNextStart();
    TestTwoStarts();
    TestLobby();
    TestWords();
    TestHeadStart();
    TestSync();
    TestResultAgain();
    TestClock();
    return TEST_RESULT();
}
