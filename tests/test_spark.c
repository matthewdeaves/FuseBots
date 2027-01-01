/*
 * test_spark.c -- Who is out: the spark on the rim, its crates (spark.c), and
 * what every machine is told of them.
 */
#include "one_machine.h"
#include "spark.h"
#include <stdlib.h>

#define COOL_OVER(slot) (gC->spark[slot].cool = 0)

/* I am out, and stood in the corner at the top left. */
static void Out(int refereeMe)
{
    Begin(refereeMe);
    gC->a[SLOT_BOT].alive = 0;          /* it would only be in the way */
    Round_Kill(SLOT_ME);
    nSent = 0;
    gC->events = 0;
}

/* A tile of floor with nothing on it */
static void Bare(int col, int row)
{
    gC->map.tiles[row][col] = TILE_FLOOR;
    MASK_SET(gC->taken, row * MAP_COLS + col);
}

static void Keys(int dx, int dy, int push)
{
    gC->inDx[0] = (signed char)dx;
    gC->inDy[0] = (signed char)dy;
    gC->inBomb[0] = (unsigned char)push;
}

/* The rim goes once round, tile beside tile, and Spark_Nearest finds each. */
static void TestRim(void)
{
    short c, r, wasC = 0, wasR = 1;
    int i, col, row, d, near, far;

    Begin(1);
    for (i = 0; i < RIM_CELLS; i++) {
        Spark_RimCell(i, &c, &r);
        CHECK(c == 0 || r == 0 || c == MAP_COLS - 1 || r == MAP_ROWS - 1, "rim");
        CHECK_EQ((c - wasC) * (c - wasC) + (r - wasR) * (r - wasR), 1, "in turn");
        CHECK_EQ(Spark_Nearest(c, r), i, "found again");
        wasC = c;
        wasR = r;
    }
    for (row = 0; row < MAP_ROWS; row++) {
        for (col = 0; col < MAP_COLS; col++) {
            Spark_RimCell(Spark_Nearest(col, row), &c, &r);
            near = abs(c - col) + abs(r - row);
            for (i = 0, far = 99; i < RIM_CELLS; i++) {
                Spark_RimCell(i, &c, &r);
                d = abs(c - col) + abs(r - row);
                if (d < far) far = d;
            }
            CHECK_EQ(near, far, "no nearer place");
        }
    }
}

/* People who are out have one, and nobody else, and only while it is played. */
static void TestWho(void)
{
    Out(1);
    CHECK(Spark_On(SLOT_ME), "me");
    CHECK(!Spark_On(SLOT_HER), "she is in");
    CHECK(!Spark_On(SLOT_BOT), "no bot");
    gC->a[SLOT_ME].left = 1;
    CHECK(!Spark_On(SLOT_ME), "not one who has gone");
    gC->a[SLOT_ME].left = 0;
    gC->phase = PHASE_SCORE;
    CHECK(!Spark_On(SLOT_ME), "nor after the round");
}

/* Right goes right along the top and down goes down along the right side; the
 * keys that do not fit the side do nothing; let go, it rests on a tile. */
static void TestRuns(void)
{
    static const struct { int at, dx, dy, way; } kCase[] = {
        { 5, 1, 0, 1 },   { 5, -1, 0, -1 },  { 5, 0, 1, 0 },  { 5, 0, -1, 0 },
        { 20, 0, 1, 1 },  { 20, 0, -1, -1 }, { 20, 1, 0, 0 },
        { 30, -1, 0, 1 }, { 30, 1, 0, -1 },  { 30, 0, 1, 0 },
        { 45, 0, -1, 1 }, { 45, 0, 1, -1 },  { 45, -1, 0, 0 },
        { 14, 0, 1, 1 },  { 14, -1, 0, -1 }, { 0, 1, 0, 1 },  { 0, 0, 1, -1 }
    };
    Spark *s = &gC->spark[SLOT_ME];
    int i;

    Out(1);
    CHECK_EQ(s->at, 1 * UNIT, "beside where it fell");
    for (i = 0; i < (int)(sizeof(kCase) / sizeof(kCase[0])); i++) {
        s->at = (short)(kCase[i].at * UNIT);
        Keys(kCase[i].dx, kCase[i].dy, 0);
        Tick(1);
        CHECK_EQ((s->at + 5 * UNIT) % (RIM_CELLS * UNIT),
                 (kCase[i].at * UNIT + kCase[i].way * UNIT / SPARK_TICKS +
                  5 * UNIT) % (RIM_CELLS * UNIT), "which way, how far");
    }
    s->at = 5 * UNIT + 3 * UNIT / SPARK_TICKS;
    Keys(0, 0, 0);
    for (i = 0; i < 3; i++) {
        CHECK(s->at != 5 * UNIT, "on its way back");
        Tick(1);
    }
    CHECK_EQ(s->at, 5 * UNIT, "at rest");
    Tick(1);
    CHECK_EQ(s->at, 5 * UNIT, "and stays");
    s->at = 5 * UNIT;
    Keys(1, 0, 0);
    Tick(60);
    CHECK_EQ(s->at, 6 * UNIT, "a long frame: a tile at most");
    Keys(0, 0, 0);
}

/* A crate: marked, then there, every eight seconds; the referee is me. */
static void TestShove(void)
{
    const Sent *m;
    int i;

    Out(1);
    gC->spark[SLOT_ME].at = 5 * UNIT;
    Bare(5, 1);
    Keys(0, 0, 1);
    for (i = 1; i < SHOVE_FIRST; i++) Tick(1);
    CHECK(!gC->shove[SLOT_ME].mark && !Last(MSG_SHOVE), "not at once");
    nSent = 0;
    Tick(1);
    m = Last(MSG_SHOVE);
    CHECK(m && m->len == 5 && m->data[2] == SLOT_ME &&
          m->data[3] == MAP_COLS + 5 && m->data[4] == SHOVE_COMES, "told of");
    CHECK(gC->events & 1 << EV_SHOVE, "heard");
    CHECK_EQ(gC->spark[SLOT_ME].cool, SHOVE_WAIT, "the next takes a while");
    for (i = 2; i < SHOVE_MARK; i++) {
        Tick(1);
        CHECK(gC->shove[SLOT_ME].mark > 0, "marked");
        CHECK_EQ(gC->map.tiles[1][5], TILE_FLOOR, "not there yet");
    }
    CHECK(i >= 30, "half a second at the least");
    nSent = 0;
    Tick(1);
    CHECK_EQ(gC->map.tiles[1][5], TILE_BLOCK, "there");
    CHECK_EQ(Last(MSG_SHOVE)->data[4], SHOVE_LANDS, "told of");
    CHECK(gC->events & 1 << EV_LAND, "heard");
    CHECK_EQ(gC->shove[SLOT_ME].mark, 0, "no mark left");
    Keys(0, 0, 0);
}

/* It gives way to whoever stands there when it would land, at any part. */
static void TestGivesWay(void)
{
    int off;

    for (off = 0; off <= 2; off++) {
        Out(1);
        Bare(5, 1);
        Bare(6, 1);
        COOL_OVER(SLOT_ME);
        Spark_RefShove(SLOT_ME, MAP_COLS + 5);
        CHECK(gC->shove[SLOT_ME].mark > 0, "on its way");
        gC->a[SLOT_HER].x = gC->a[SLOT_HER].tx = (short)(5 * UNIT + off * UNIT / 2);
        gC->a[SLOT_HER].y = gC->a[SLOT_HER].ty = UNIT;
        Tick(SHOVE_MARK);
        CHECK_EQ(gC->map.tiles[1][5], off == 2 ? TILE_BLOCK : TILE_FLOOR,
                 "only on a tile that is clear");
        CHECK_EQ(Last(MSG_SHOVE)->data[4], off == 2 ? SHOVE_LANDS : SHOVE_LOST,
                 "told of");
        CHECK(gC->a[SLOT_HER].alive, "it hurts nobody");
        CHECK_EQ(gC->spark[SLOT_ME].cool <= SHOVE_AGAIN, off < 2, "sooner again");
    }
}

/* From every place on the rim it slides in up to what stands in its way, and
 * from a corner not at all. */
static void TestSides(void)
{
    int i;

    Out(1);
    for (i = 0; i < MAX_PLAYERS; i++) {         /* in nobody's way */
        gC->a[i].x = gC->a[i].tx = MAP_COLS / 2 * UNIT;
        gC->a[i].y = gC->a[i].ty = MAP_ROWS / 2 * UNIT;
    }
    for (i = 0; i < RIM_CELLS; i++) {
        short c, r;
        int tc, tr, corner, far;

        Spark_RimCell(i, &c, &r);
        tc = c < 1 ? 1 : c > MAP_COLS - 2 ? MAP_COLS - 2 : c;
        tr = r < 1 ? 1 : r > MAP_ROWS - 2 ? MAP_ROWS - 2 : r;
        corner = tc != c && tr != r;
        for (far = 1; far < 4; far++) {
            int dc = tc - c, dr = tr - r;

            Bare(tc + (far - 1) * dc * !corner, tr + (far - 1) * dr * !corner);
            if (!corner)
                gC->map.tiles[tr + far * dr][tc + far * dc] = TILE_BLOCK;
            gC->shove[SLOT_ME].mark = 0;
            gC->spark[SLOT_ME].at = (short)(i * UNIT);
            COOL_OVER(SLOT_ME);
            Keys(0, 0, 1);
            Tick(1);
            CHECK_EQ(gC->shove[SLOT_ME].mark > 0, !corner, "none from a corner");
            if (!corner)
                CHECK_EQ(gC->shove[SLOT_ME].cell, (tr + (far - 1) * dr) *
                         MAP_COLS + tc + (far - 1) * dc, "as far as it goes");
        }
    }
    Keys(0, 0, 0);
}

/* Every tile that a crate can come to, and from no farther than where somebody
 * stands: the way in is free up to column 4 on the left, and so on round. */
static void TestReaches(void)
{
    static const struct { short c, r; } kTile[4] = {
        { 4, 5 }, { MAP_COLS - 5, 5 }, { 5, 4 }, { 5, MAP_ROWS - 5 }
    };
    int i, k, dc, dr, c, r;

    for (i = 0; i < 4; i++) {
        Out(1);
        for (k = 0; k < MAX_PLAYERS; k++) {
            gC->a[k].x = gC->a[k].tx = UNIT;
            gC->a[k].y = gC->a[k].ty = UNIT;
        }
        for (r = 1; r < MAP_ROWS - 1; r++)
            for (c = 1; c < MAP_COLS - 1; c++)
                gC->map.tiles[r][c] = TILE_BLOCK;
        dc = i == 0 ? -1 : i == 1;
        dr = i == 2 ? -1 : i == 3;
        c = kTile[i].c;
        r = kTile[i].r;
        CHECK(!Spark_Reaches(r * MAP_COLS + c), "a crate is there");
        for (k = 0; k < 4; k++) Bare(c + k * dc, r + k * dr);
        for (k = 0; k < 4; k++)
            CHECK(Spark_Reaches((r + k * dr) * MAP_COLS + c + k * dc),
                  "from one side only");
        gC->a[SLOT_HER].x = gC->a[SLOT_HER].tx = (short)((c + dc) * UNIT);
        gC->a[SLOT_HER].y = gC->a[SLOT_HER].ty = (short)((r + dr) * UNIT);
        CHECK(!Spark_Reaches(r * MAP_COLS + c), "not past her");
        CHECK(!Spark_Reaches((r + dr) * MAP_COLS + c + dc), "nor onto her");
        CHECK(Spark_Reaches((r + 2 * dr) * MAP_COLS + c + 2 * dc), "before her");
    }
}

/* ... and to a bomb laid, or a fire that came, while it was on its way. */
static void TestTileTaken(void)
{
    int what;

    for (what = 0; what < 3; what++) {
        Out(1);
        Bare(5, 1);
        COOL_OVER(SLOT_ME);
        Spark_RefShove(SLOT_ME, MAP_COLS + 5);
        Tick(SHOVE_MARK - 1);
        CHECK(gC->shove[SLOT_ME].mark > 0, "on its way");
        if (what == 1) Round_AddBomb(8, 5, 1, 1, 0);
        if (what == 2) {
            gC->flameT[1][5] = 9;
            gC->lit |= 1 << 1;
        }
        Tick(1);
        CHECK_EQ(gC->map.tiles[1][5], what ? TILE_FLOOR : TILE_BLOCK,
                 "never on a bomb nor into a fire");
        CHECK_EQ(Last(MSG_SHOVE)->data[4], what ? SHOVE_LOST : SHOVE_LANDS,
                 "told of");
        CHECK_EQ(gC->bombGrid[1][5] != 0, what == 1, "the bomb is there yet");
    }
}

/* Where none may come, and who may not send one. */
static void TestRefused(void)
{
    static const int kCell[] = { 0, 5, MAP_COLS * (MAP_ROWS - 1) + 4,
                                 MAP_CELLS - 1 };
    int i;

    Out(1);
    COOL_OVER(SLOT_ME);
    for (i = 0; i < (int)(sizeof(kCell) / sizeof(kCell[0])); i++) {
        Bare(kCell[i] % MAP_COLS, kCell[i] / MAP_COLS);
        Spark_RefShove(SLOT_ME, kCell[i]);
        CHECK(!gC->shove[SLOT_ME].mark && !nSent, "not on the rim");
    }
    /* the walls come in: it slides over them and on, but past no crate */
    gC->map.tiles[2][6] = TILE_BLOCK;
    Bare(6, 3);
    gC->map.tiles[3][5] = gC->map.tiles[3][7] = gC->map.tiles[4][6] =
        TILE_BLOCK;
    gC->map.tiles[1][6] = TILE_WALL;
    Spark_RefShove(SLOT_ME, MAP_COLS * 3 + 6);
    CHECK(!gC->shove[SLOT_ME].mark, "not past a crate");
    Bare(6, 2);
    Spark_RefShove(SLOT_ME, MAP_COLS * 2 + 6);
    CHECK_EQ(gC->shove[SLOT_ME].cell, MAP_COLS * 2 + 6,
             "less far than it could: somebody stood there on her machine");
    gC->shove[SLOT_ME].mark = 0;
    COOL_OVER(SLOT_ME);
    nSent = 0;
    gC->map.tiles[1][6] = gC->map.tiles[2][6] = gC->map.tiles[3][6] =
        gC->map.tiles[4][6] = TILE_WALL;
    Bare(6, 5);
    Spark_RefShove(SLOT_ME, MAP_COLS * 5 + 6);
    CHECK_EQ(gC->shove[SLOT_ME].cell, MAP_COLS * 5 + 6, "over all the walls");
    gC->shove[SLOT_ME].mark = 0;
    COOL_OVER(SLOT_ME);
    gC->map.tiles[1][6] = TILE_BLOCK;
    Spark_RefShove(SLOT_ME, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_ME].mark, "a crate is there");
    Bare(6, 1);
    Round_AddBomb(8, 6, 1, 1, 0);
    Spark_RefShove(SLOT_ME, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_ME].mark, "a bomb is there");
    Round_RemoveBomb(8);
    gC->flameT[1][6] = 1;
    Spark_RefShove(SLOT_ME, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_ME].mark, "it burns");
    gC->flameT[1][6] = 0;
    gC->drop[MAP_COLS + 6] = PW_BOMB + 1;
    gC->taken[(MAP_COLS + 6) / 8] = 0;
    Spark_RefShove(SLOT_ME, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_ME].mark, "somebody's pickup");
    gC->drop[MAP_COLS + 6] = PW_NONE + 1;
    gC->settleAt = now;
    Spark_RefShove(SLOT_ME, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_ME].mark, "the round is decided");
    gC->settleAt = 0;
    Spark_RefShove(SLOT_HER, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_HER].mark, "she is in");
    gC->a[SLOT_HER].alive = 0;
    COOL_OVER(SLOT_HER);
    gC->spark[SLOT_ME].cool = 1;
    Spark_RefShove(SLOT_ME, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_ME].mark, "too soon");
    COOL_OVER(SLOT_ME);
    Spark_RefShove(SLOT_ME, MAP_COLS + 6);
    CHECK(gC->shove[SLOT_ME].mark > 0, "now");
    Spark_RefShove(SLOT_HER, MAP_COLS + 6);
    CHECK(!gC->shove[SLOT_HER].mark, "one at a time on a tile");
}

/* I am not the referee: I ask, once in half a second, and do as I am told. */
static void TestAsks(void)
{
    unsigned char m[6];
    int i;

    Out(0);
    gC->spark[SLOT_ME].at = 5 * UNIT;
    Bare(5, 1);
    COOL_OVER(SLOT_ME);
    Keys(0, 0, 1);
    for (i = 0; i < SHOVE_ASK_TICKS; i++) Tick(1);
    CHECK_EQ(Count(MSG_SHOVE, HER), 1, "asked the referee");
    CHECK_EQ(Last(MSG_SHOVE)->data[4], SHOVE_ASK, "asked");
    CHECK(!gC->shove[SLOT_ME].mark, "nothing yet");
    Tick(1);
    CHECK_EQ(Count(MSG_SHOVE, HER), 2, "no answer: again");
    Keys(0, 0, 0);
    NetWire_PutU16(m, ROUND);
    m[2] = SLOT_ME;
    m[3] = MAP_COLS + 5;
    m[4] = SHOVE_COMES;
    Hear(HIM, MSG_SHOVE, m, 5);
    CHECK(!gC->shove[SLOT_ME].mark, "not his to say");
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK_EQ(gC->shove[SLOT_ME].mark, SHOVE_MARK, "marked");
    for (i = 0; i < SHOVE_MARK + 20; i++) Tick(1);
    CHECK_EQ(gC->map.tiles[1][5], TILE_FLOOR, "it lands when she says so");
    m[4] = SHOVE_LANDS;
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK_EQ(gC->map.tiles[1][5], TILE_BLOCK, "there");
    m[3] = MAP_COLS * 6 + 7;
    Bare(7, 6);
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK_EQ(gC->map.tiles[6][7], TILE_BLOCK, "where she says");
    m[3] = MAP_COLS * 4 + 7;
    Bare(7, 4);
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK_EQ(gC->map.tiles[4][7], TILE_BLOCK, "her walls may be ahead of mine");
    m[3] = MAP_COLS * MAP_ROWS;
    Hear(HER, MSG_SHOVE, m, 5);
    m[3] = MAP_COLS * 6;
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK_EQ(gC->map.tiles[6][0], TILE_WALL, "never on the rim or beyond");
}

/* She is out and asks me, the referee. */
static void TestAsked(void)
{
    unsigned char m[5];

    Out(1);
    gC->a[SLOT_HER].alive = 0;
    Bare(5, 1);
    COOL_OVER(SLOT_HER);
    NetWire_PutU16(m, ROUND);
    m[2] = SLOT_HER;
    m[3] = MAP_COLS + 5;
    m[4] = SHOVE_ASK;
    Hear(HIM, MSG_SHOVE, m, 5);
    CHECK(!gC->shove[SLOT_HER].mark, "he does not ask for her");
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK(gC->shove[SLOT_HER].mark > 0, "she does");
    Tick(SHOVE_MARK);
    CHECK_EQ(gC->map.tiles[1][5], TILE_BLOCK, "there");
    Bare(6, 1);
    m[3] = MAP_COLS + 6;
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK(!gC->shove[SLOT_HER].mark, "the next is too soon");
    CHECK_EQ(gC->spark[SLOT_HER].cool, SHOVE_WAIT - SHOVE_MARK, "by the clock");
    gC->closed = 1;
    gC->settleAt = 0;           /* nobody is in any more */
    COOL_OVER(SLOT_HER);
    Hear(HER, MSG_SHOVE, m, 5);
    CHECK_EQ(gC->spark[SLOT_HER].cool, SHOVE_WAIT / 2, "sooner once walls fall");
}

/* Her spark comes to where she says it is, the shorter way. */
static void TestFollow(void)
{
    unsigned char m[8];
    Spark *s;
    int i;

    Out(0);
    s = &gC->spark[SLOT_HER];
    NetWire_PutU16(m, ROUND);
    m[2] = SLOT_HER;
    m[3] = 16;
    NetWire_PutU16(m + 4, 1 * UNIT);
    NetWire_PutU16(m + 6, 0);
    Hear(HER, MSG_POS, m, 8);
    CHECK_EQ(s->to, 0, "she is in: no spark");
    Round_Kill(SLOT_HER);
    s->at = s->to = (RIM_CELLS - 1) * UNIT;
    Hear(HER, MSG_POS, m, 8);
    CHECK_EQ(s->to, UNIT, "there");
    for (i = 0; i < 20 && s->at != s->to; i++) {
        Tick(1);
        CHECK(s->at <= UNIT || s->at >= (RIM_CELLS - 1) * UNIT, "the short way");
    }
    CHECK(i > 5 && i < 16, "it runs");
    NetWire_PutU16(m + 4, 20 * UNIT);
    Hear(HER, MSG_POS, m, 8);
    Tick(1);
    CHECK_EQ(s->at, 20 * UNIT, "far off: there at once");
    NetWire_PutU16(m + 4, RIM_CELLS * UNIT);
    Hear(HER, MSG_POS, m, 8);
    CHECK_EQ(s->to, 20 * UNIT, "no such place");
}

/* What I tell of my spark. */
static void TestTells(void)
{
    const Sent *m;

    Out(1);
    gC->spark[SLOT_ME].at = 7 * UNIT;
    Keys(1, 0, 0);
    Tick(POS_BEAT_TICKS);
    Keys(0, 0, 0);
    m = Last(MSG_POS);
    CHECK(m && m->data[2] == SLOT_ME && m->data[3] == 16 &&
          NetWire_GetU16(m->data + 4) == 8 * UNIT &&
          NetWire_GetU16(m->data + 6) == 0, "where on the rim");
}

/* What a crate hides is drawn as for any other, on every machine the same,
 * and one who comes late hears of crates the round did not begin with. */
static void TestLate(void)
{
    static Core late;
    Core *was = gC;
    const Sent *m;
    int seed, hides = 0, item;

    for (seed = 1; seed <= 60; seed++) {
        Out(1);
        gC->seed = (unsigned long)seed * 7919;
        (void)Round_Powerup(2, 1);              /* looked at while bare */
        CHECK(!Map_HasBlock(2, 1), "none here at first");
        Round_Lay(2, 1);
        CHECK(Map_HasBlock(2, 1), "one now");
        late = *gC;
        CHECK(Round_Destroy(2, 1), "it breaks like any other");
        item = Round_Powerup(2, 1);
        hides += item != PW_NONE;
        nSent = 0;
        Session_SendSync(0);
        m = Last(MSG_SYNC);
        gC = &late;
        gC->laid[1] &= (TileBits)~(1 << 2);     /* it never heard of it */
        gC->map.tiles[1][2] = TILE_FLOOR;
        gC->drop[MAP_COLS + 2] = PW_NONE + 1;
        gC->refIdx = 1;                         /* she says it, to me */
        Hear(gC->order[1], MSG_SYNC, m->data, m->len);
        CHECK(Map_HasBlock(2, 1), "heard of");
        CHECK_EQ(gC->map.tiles[1][2], TILE_FLOOR, "and that it is broken");
        CHECK_EQ(Round_Powerup(2, 1), item, "with the same in it");
        gC->laid[1] |= 1 << 3;                  /* another referee's */
        gC->map.tiles[1][3] = TILE_BLOCK;
        Hear(gC->order[1], MSG_SYNC, m->data, m->len);
        CHECK(!Map_HasBlock(3, 1) && gC->map.tiles[1][3] == TILE_FLOOR,
              "what she never laid goes");
        gC = was;
    }
    CHECK(hides > 8 && hides < 40, "now and then a pickup");
}

int main(void)
{
    TestRim();
    TestWho();
    TestRuns();
    TestShove();
    TestGivesWay();
    TestReaches();
    TestTileTaken();
    TestSides();
    TestRefused();
    TestAsks();
    TestAsked();
    TestFollow();
    TestTells();
    TestLate();
    return TEST_RESULT();
}
