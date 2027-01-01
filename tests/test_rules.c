/*
 * test_rules.c -- The rules of a round one at a time, at their limits: how
 * fast, how far, how many, how long (round.c). Whole rounds of several
 * machines are test_sim.c's.
 */
#include "one_machine.h"
#include "tally.h"

static const signed char kDx[4] = { 0, 0, -1, 1 };  /* up down left right */
static const signed char kDy[4] = { -1, 1, 0, 0 };

/* A round without crates; the bot far off and out of it. */
static void Open(int refereeMe)
{
    int c, r;

    Begin(refereeMe);
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            if (Map_HasBlock(c, r)) gC->map.tiles[r][c] = TILE_FLOOR;
        }
    }
    gC->tileSeq++;
    memset(gC->drop, PW_NONE + 1, sizeof(gC->drop));    /* and nothing under */
    gC->a[SLOT_BOT].alive = 0;
}

static void Put(int slot, int x, int y)
{
    Actor *a = &gC->a[slot];

    a->x = a->tx = (short)x;
    a->y = a->ty = (short)y;
}

static void Go(int dir, int ticks, int dt)
{
    gC->inDx[0] = kDx[dir - 1];
    gC->inDy[0] = kDy[dir - 1];
    for (; ticks > 0; ticks -= dt) Tick(dt);
    gC->inDx[0] = gC->inDy[0] = 0;
}

/* ---- Walking ---- */

/* A tile takes as long whichever way one goes and however long the frames
 * are: a slow Mac's player is no slower. */
static void TestSpeed(void)
{
    static const short kTicks[SPEED_MAX + 1] = { 12, 10, 9, 8 };
    static const signed char kFrame[4] = { 1, 2, 4, 12 };
    const Actor *a = &gC->a[SLOT_ME];
    int speed, dir, i;

    for (speed = 0; speed <= SPEED_MAX; speed++) {
        CHECK_EQ(Round_SpeedTicks(speed), kTicks[speed], "ticks a tile");
        for (dir = 1; dir <= 4; dir++) {
            for (i = 0; i < 4; i++) {
                int ticks = kTicks[speed] * kFrame[i], tiles = kFrame[i];
                int fast = tiles > 4 ? 4 : tiles, x, y;

                ticks = ticks / tiles * fast;
                if (ticks % kFrame[i]) continue;
                Open(1);
                gC->a[SLOT_ME].speed = (unsigned char)speed;
                Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
                x = 7 * UNIT + kDx[dir - 1] * fast * UNIT;
                y = 7 * UNIT + kDy[dir - 1] * fast * UNIT;
                Go(dir, ticks, kFrame[i]);
                CHECK(a->x == x && a->y == y, "so many tiles in that time");
                CHECK_EQ(a->facing, dir, "looks where it goes");
                CHECK_EQ(a->moving, 1, "walks");
                Tick(1);
                CHECK(a->x == x && a->y == y && !a->moving, "and stands");
            }
        }
    }
    CHECK_EQ(Round_SpeedTicks(-1), 12, "no slower");
    CHECK_EQ(Round_SpeedTicks(SPEED_MAX + 1), 8, "no faster");
}

/* Walls, crates and bombs stop one at their edge, from every side. */
static void TestStops(void)
{
    const Actor *a = &gC->a[SLOT_ME];
    int dir, what;

    for (dir = 1; dir <= 4; dir++) {
        for (what = 0; what < 3; what++) {
            int c = 7 + 2 * kDx[dir - 1], r = 7 + 2 * kDy[dir - 1];

            Open(1);
            if (what == 2) Round_AddBomb(8, c, r, 1, 0);
            else gC->map.tiles[r][c] = (unsigned char)(what ? TILE_BLOCK : TILE_WALL);
            Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
            Go(dir, 40, 1);
            CHECK_EQ(a->x, (7 + kDx[dir - 1]) * UNIT, "stops at its edge");
            CHECK_EQ(a->y, (7 + kDy[dir - 1]) * UNIT, "stops at its edge");
        }
    }
}

/* An SE's frame of a third of a second is walked in slices: what is crossed
 * on the way counts, and a bomb lies where the player last saw himself. */
static void TestLongFrame(void)
{
    Actor *a = &gC->a[SLOT_ME];
    int shield;

    for (shield = 0; shield <= 1; shield++) {
        Open(1);
        a->shields = (unsigned char)shield;
        memset(gC->drop, PW_FLAME + 1, sizeof(gC->drop));
        gC->flameT[7][8] = FLAME_TICKS;
        gC->flameBy[7][8] = SLOT_HIM;
        gC->lit = 1 << 7;
        Put(SLOT_ME, 6 * UNIT, 7 * UNIT);
        Round_Burn(6, 7);
        Go(DIR_RIGHT, 20, 20);
        CHECK_EQ(a->alive, shield, "burnt on the way, not only at its end");
        CHECK_EQ(a->broken, shield, "or the shield was");
        if (shield) CHECK_EQ(a->x, 6 * UNIT + 20 * UNIT / 12, "as far as ever");
        CHECK_EQ(MASK_GET(gC->taken, 7 * MAP_COLS + 7), 1, "picked up in passing");
        if (shield) CHECK_EQ(a->safeT, SHIELD_SAFE_TICKS - 4, "safe since 16");
    }
    Open(1);                                /* one that burnt out on the way */
    gC->flameT[7][8] = 4;
    gC->lit = 1 << 7;
    Put(SLOT_ME, 6 * UNIT, 7 * UNIT);
    Go(DIR_RIGHT, 20, 20);
    CHECK(a->alive, "a flame is gone when its time is up");
    CHECK_EQ(gC->flameT[7][8], 0, "out");
    Open(1);                                /* and one that has just come */
    gC->flameT[7][7] = FLAME_TICKS;
    gC->lit = 1 << 7;
    Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
    Go(DIR_RIGHT, 20, 20);
    CHECK(!a->alive, "burns where it stood");
    CHECK(a->x < 8 * UNIT, "and gets no further");
    Open(1);                                /* also if it is nearly out */
    gC->flameT[7][7] = 3;
    gC->lit = 1 << 7;
    Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
    Go(DIR_RIGHT, 20, 20);
    CHECK(!a->alive, "it was there at the start");

    Open(1);
    a->bombsMax = 3;
    Put(SLOT_ME, 4 * UNIT, 7 * UNIT);
    gC->inBomb[0] = 1;
    Go(DIR_RIGHT, 20, 20);
    gC->inBomb[0] = 0;
    CHECK_EQ(Round_LiveBombs(), 1, "one press, one bomb");
    CHECK(gC->bombs[0].on && gC->bombs[0].col == 4, "where it began");
}

/* ---- Bombs ---- */

static void Drop(void)
{
    gC->inBomb[0] = 1;
    Tick(1);
    gC->inBomb[0] = 0;
}

static void TestPlacing(void)
{
    Actor *a = &gC->a[SLOT_ME];
    const Sent *s;
    int i, n;

    Open(0);
    a->range = 3;
    a->pierce = 1;
    Put(SLOT_ME, 6 * UNIT + 127, 7 * UNIT);
    Drop();
    CHECK(gC->bombs[0].on && gC->bombs[0].col == 6 && gC->bombs[0].row == 7,
          "on the tile its middle is over");
    s = Last(MSG_BOMB);
    CHECK(s && s->len == 8 && s->to == 0, "everyone is told");
    if (!s) return;
    CHECK(NetWire_GetU16(s->data) == ROUND && s->data[2] == 0 &&
          s->data[3] == SLOT_ME && s->data[4] == 6 && s->data[5] == 7 &&
          s->data[6] == 3 && s->data[7] == 1, "of all of it");
    Put(SLOT_ME, 8 * UNIT, 7 * UNIT);
    Drop();
    CHECK_EQ(Round_LiveBombs(), 1, "no more than one at first");

    for (n = 1; n <= BOMBS_MAX; n++) {
        Open(0);
        a->bombsMax = (unsigned char)n;
        a->nextBomb = 5;                    /* they go round the eight */
        for (i = 0; i < BOMBS_MAX + 1; i++) {
            Put(SLOT_ME, (1 + i) * UNIT, 7 * UNIT);
            Drop();
            Drop();                         /* never two on a tile */
            CHECK_EQ(Round_LiveBombs(), i < n ? i + 1 : n, "as many as it has");
            if (i < n) CHECK_EQ(gC->bombs[(5 + i) % 8].col, 1 + i, "the next");
        }
    }
    for (i = 0; i < MAX_BOMBS; i++)
        CHECK(i < 8 || !gC->bombs[i].on, "all of them mine");
    /* a number still in use is passed over */
    Open(0);
    a->bombsMax = 2;
    a->nextBomb = 5;
    Round_AddBomb(5, 1, 7, 1, 0);
    Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
    Drop();
    CHECK(gC->bombs[6].on && gC->bombs[6].col == 7, "the next free one");
    /* nor into a wall that has come down on me */
    Open(0);
    Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
    gC->map.tiles[7][7] = TILE_WALL;
    Drop();
    CHECK_EQ(Round_LiveBombs(), 0, "no room");
}

/* Put down at 0 it blows up 180 ticks later, burns 30 and crumbles 24. */
static void TestFuse(void)
{
    const Sent *s;
    int i;

    Open(1);
    gC->map.tiles[7][5] = TILE_BLOCK;
    Round_AddBomb(8, 7, 7, 2, 0);
    Round_AddBomb(9, 9, 7, 1, 0);           /* caught by the first */
    gC->bombs[9].fuse = 200;
    for (i = 1; i < FUSE_TICKS; i++) Tick(1);
    CHECK_EQ(Round_LiveBombs(), 2, "not yet");
    CHECK_EQ(gC->flameT[7][7], 0, "no flame");
    Tick(1);
    CHECK_EQ(Round_LiveBombs(), 0, "both at once");
    CHECK_EQ(gC->flameT[7][7], FLAME_TICKS, "in flame");
    CHECK_EQ(gC->flameT[7][10], FLAME_TICKS, "the second one's too");
    CHECK_EQ(gC->flameT[7][4], 0, "a crate stops it");
    CHECK_EQ(gC->crumbleT[7][5], CRUMBLE_TICKS, "and breaks");
    CHECK_EQ(gC->crates[SLOT_HER], 1, "her crate");
    s = Last(MSG_BLAST);
    CHECK(s && s->data[2] == 9 && s->data[3] == 9 && s->data[4] == 7 &&
          s->data[5] == SLOT_HER && s->data[6] == 1 && s->data[7] == 1 &&
          s->data[8] == 1 && s->data[9] == 1 && s->data[10] == 0 &&
          s->len == BLAST_HEAD, "everyone is told");
    for (i = 1; i < CRUMBLE_TICKS; i++) Tick(1);
    CHECK_EQ(gC->crumbleT[7][5], 1, "crumbling");
    Tick(1);
    CHECK_EQ(gC->crumbleT[7][5], 0, "gone");
    for (i = CRUMBLE_TICKS + 1; i < FLAME_TICKS; i++) Tick(1);
    CHECK_EQ(gC->flameT[7][7], 1, "still burns");
    Tick(1);
    CHECK_EQ(gC->flameT[7][7], 0, "out");
    CHECK_EQ(gC->lit, 0, "nothing left to count");
}

static int Piece(int c, int r)
{
    return gC->flameT[r][c] ? gC->flamePiece[r][c] : -1;
}

/* Each tile's flame has the shape that joins up with its neighbours. */
static void TestShapes(void)
{
    static const unsigned char kArms[4] = { 2, 2, 2, 2 };
    static const unsigned char kLong[4] = { 0, 0, 3, 3 };
    static const unsigned char kTall[4] = { 5, 3, 0, 0 };
    int c, r, n;

    Open(1);
    Round_Blast(0, 7, 7, SLOT_ME, kArms);
    CHECK_EQ(Piece(7, 7), FLAME_CENTRE, "centre");
    CHECK_EQ(Piece(7, 6), FLAME_UPDOWN, "up");
    CHECK_EQ(Piece(7, 5), FLAME_END_UP, "its end");
    CHECK_EQ(Piece(7, 8), FLAME_UPDOWN, "down");
    CHECK_EQ(Piece(7, 9), FLAME_END_DOWN, "its end");
    CHECK_EQ(Piece(6, 7), FLAME_ACROSS, "left");
    CHECK_EQ(Piece(5, 7), FLAME_END_LEFT, "its end");
    CHECK_EQ(Piece(8, 7), FLAME_ACROSS, "right");
    CHECK_EQ(Piece(9, 7), FLAME_END_RIGHT, "its end");
    CHECK_EQ(Piece(10, 7), -1, "and no further");
    CHECK_EQ(Piece(7, 4), -1, "and no further");
    Round_Blast(8, 9, 7, SLOT_HIM, kLong);         /* over the first, further on */
    CHECK_EQ(Piece(9, 7), FLAME_ACROSS, "another's centre, in a line");
    CHECK_EQ(Piece(8, 7), FLAME_ACROSS, "in line");
    CHECK_EQ(Piece(7, 7), FLAME_CENTRE, "the first one's centre");
    CHECK_EQ(Piece(6, 7), FLAME_ACROSS, "a longer arm beats an end");
    CHECK_EQ(gC->flameBy[7][6], SLOT_HER, "hers now");
    CHECK_EQ(gC->flameBy[7][5], SLOT_ME, "still mine");
    CHECK_EQ(gC->flameFrom[7][6], SLOT_HIM, "he set hers off");
    CHECK_EQ(gC->flameFrom[7][5], SLOT_ME, "nobody set mine off");
    Round_Blast(8, 7, 9, SLOT_HER, kLong);         /* across the lower end */
    CHECK_EQ(Piece(7, 9), FLAME_CENTRE, "crossing");
    /* in a corridor the middle is straight, either way */
    Open(1);
    Round_Blast(0, 7, 7, SLOT_ME, kLong);
    CHECK_EQ(Piece(7, 7), FLAME_ACROSS, "arms to the sides only");
    Open(1);
    Round_Blast(0, 7, 7, SLOT_ME, kTall);
    CHECK_EQ(Piece(7, 7), FLAME_UPDOWN, "arms up and down only");
    /* a number too high goes no further than a blast can */
    Open(1);
    {
        static const unsigned char kHuge[4] = { 255, 255, 255, 255 };

        Round_Blast(0, 1, 7, SLOT_ME, kHuge);
    }
    for (r = n = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            n += gC->flameT[r][c] != 0;
            if (r == 7) CHECK_EQ(gC->flameT[7][c] != 0, c <= 1 + RANGE_MAX,
                                 "eight tiles at most");
        }
    }
    CHECK_EQ(n, 1 + 1 + RANGE_MAX + 7 + 5, "and none outside the map");
    /* the same up and down */
    Open(1);
    Round_Blast(0, 7, 5, SLOT_ME, kArms);
    Round_Blast(8, 7, 7, SLOT_HER, kTall);
    CHECK_EQ(Piece(7, 6), FLAME_UPDOWN, "in line");
    CHECK_EQ(Piece(7, 3), FLAME_UPDOWN, "a longer arm beats an end");
    CHECK_EQ(Piece(7, 5), FLAME_CENTRE, "the first one's centre");
    Round_Blast(0, 7, 5, SLOT_ME, kArms);
    CHECK_EQ(Piece(7, 3), FLAME_UPDOWN, "still an arm");
}

/* A flame kills an eighth of a tile in, from each side, and no less. */
static void TestTouch(void)
{
    int dir, in;

    for (dir = 1; dir <= 4; dir++) {
        for (in = 0; in <= 1; in++) {
            int off = UNIT - HIT_INSET - in;

            Open(1);
            gC->flameT[7][7] = FLAME_TICKS;
            gC->flameBy[7][7] = SLOT_HER;
            gC->lit = 1 << 7;
            Put(SLOT_ME, 7 * UNIT + kDx[dir - 1] * off,
                7 * UNIT + kDy[dir - 1] * off);
            Tick(1);
            CHECK_EQ(gC->a[SLOT_ME].alive, !in, "just touched");
            CHECK_EQ(gC->knocks[SLOT_HER], in, "her doing");
            CHECK_EQ(Last(MSG_KILLED) != 0, in, "told of");
            if (in) CHECK_EQ(Last(MSG_KILLED)->data[3], SLOT_HER, "by her");
        }
    }
}

/* A shield takes the flame, and for 90 ticks nothing else can hurt. */
static void TestShield(void)
{
    Actor *a = &gC->a[SLOT_ME];
    const Sent *s;
    int i;

    Open(1);
    a->shields = 1;
    Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
    for (i = 0; i <= SHIELD_SAFE_TICKS; i++) {
        CHECK(a->alive, "alive");
        gC->flameT[7][7] = FLAME_TICKS;
        gC->lit = 1 << 7;
        Tick(1);
        CHECK(!Round_HasShield(SLOT_ME), "broken");
    }
    CHECK(!a->alive, "the next flame after that");
    s = Last(MSG_HIT);
    CHECK(s && s->data[2] == SLOT_ME && s->data[3] == 1, "told of once");
    CHECK_EQ(gC->knocks[SLOT_ME], 0, "one's own flame is no knockout");
    CHECK_EQ(a->deathT, DEATH_TICKS, "falls");
    Tick(1);
    CHECK_EQ(a->deathT, DEATH_TICKS - 1, "falling");
}

/* Whose flame it was: one beside me that does not reach me had no part. */
static void TestWhose(void)
{
    int near;

    for (near = 0; near <= 1; near++) {
        Open(1);
        gC->flameT[7][7] = gC->flameT[7][8] = FLAME_TICKS;
        gC->flameBy[7][7] = SLOT_ME;
        gC->flameBy[7][8] = SLOT_HIM;
        gC->flameFrom[7][7] = SLOT_BOT;
        gC->flameFrom[7][8] = SLOT_HER;
        gC->lit = 1 << 7;
        Put(SLOT_ME, 7 * UNIT + HIT_INSET + near, 7 * UNIT);
        Tick(1);
        CHECK_EQ(Last(MSG_KILLED)->data[3], near ? SLOT_HIM : SLOT_ME, "whose");
        CHECK_EQ(Last(MSG_KILLED)->data[4], near ? SLOT_HER : SLOT_BOT,
                 "whose bomb began it");
        CHECK_EQ(gC->knocks[SLOT_HIM], near, "a knockout for him, or none");
        CHECK_EQ(gC->by[SLOT_ME], near ? SLOT_HIM : SLOT_ME, "kept");
        CHECK_EQ(gC->chain[SLOT_ME], near ? SLOT_HER : SLOT_BOT, "kept");
        CHECK_EQ(gC->by[SLOT_HER], CAUGHT_NONE, "she is in");
    }
}

/* However often a death is told of, it is one knockout. */
static void TestKnockedOnce(void)
{
    unsigned char m[5];
    int slot;

    NetWire_PutU16(m, ROUND);
    m[3] = m[4] = SLOT_ME;
    for (slot = SLOT_HER; slot <= SLOT_HIM; slot++) {
        Open(1);
        m[2] = (unsigned char)slot;
        Hear(slot == SLOT_HER ? HER : HIM, MSG_KILLED, m, 5);
        Hear(slot == SLOT_HER ? HER : HIM, MSG_KILLED, m, 5);
        CHECK_EQ(gC->knocks[SLOT_ME], 1, "once");
    }
    Hear(HER, MSG_KILLED, (m[2] = SLOT_HER, m), 5);
    CHECK_EQ(gC->knocks[SLOT_ME], 2, "and one for each");
    m[3] = 4;                               /* nobody's flame */
    m[4] = CAUGHT_WALL;
    Open(1);
    Hear(HER, MSG_KILLED, m, 5);
    CHECK_EQ(gC->by[SLOT_HER], CAUGHT_NONE, "no such slot");
    CHECK_EQ(gC->chain[SLOT_HER], CAUGHT_WALL, "a wall");
    CHECK(!gC->a[SLOT_HER].alive, "out all the same");
}

/* One whose machine leaves is not seen to fall. */
static void TestLeaves(void)
{
    unsigned char m[2];

    Open(1);
    gC->a[SLOT_HER].shields = 1;
    Round_Kill(SLOT_HER);
    NetWire_PutU16(m, ROUND);
    Hear(HER, MSG_LEAVE, m, 2);
    CHECK(gC->a[SLOT_HER].left && !gC->a[SLOT_HER].alive, "gone");
    CHECK_EQ(gC->a[SLOT_HER].deathT, 0, "at once");
    CHECK_EQ(gC->a[SLOT_HER].broken, 1, "with its shield");
}

/* A bomb whose blast nobody tells of goes after five seconds, and the next
 * with its number has the whole time again. */
static void TestGhostBomb(void)
{
    int again, i;

    Open(0);
    for (again = 0; again < 2; again++) {
        gC->refHeard = gC->now;             /* or I would give up on her */
        Round_AddBomb(8, 7, 7, 1, 0);
        for (i = 0; i < FUSE_TICKS + GHOST_BOMB_TICKS; i++) Tick(1);
        CHECK_EQ(gC->bombs[8].on, 1, "its blast may still come");
        Tick(1);
        CHECK_EQ(gC->bombs[8].on, 0, "it will not");
    }
}

/* ---- Kicking ---- */

/* A kicked bomb goes on until something is in its way: a wall, a crate,
 * another bomb, a player; or as far as its fuse lets it. */
static void TestKicked(void)
{
    static const struct { int what, stops; } kWay[] = {
        { 0, 13 }, { 1, 9 }, { 2, 9 }, { 3, 9 }, { 4, 9 }, { 5, 10 }, { 6, 13 },
        { 7, 6 }
    };
    const CBomb *b = &gC->bombs[8];
    const Sent *s;
    int i;

    for (i = 0; i < 8; i++) {
        Open(1);
        gC->a[SLOT_ME].kick = 1;
        Put(SLOT_ME, 5 * UNIT, 7 * UNIT);
        Round_AddBomb(8, 6, 7, 1, 0);
        switch (kWay[i].what) {
        case 1: gC->map.tiles[7][10] = TILE_WALL; break;
        case 2: gC->map.tiles[7][10] = TILE_BLOCK; break;
        case 3: Round_AddBomb(9, 10, 7, 1, 0); break;
        case 4: Put(SLOT_HER, 10 * UNIT + 223, 7 * UNIT); break;
        case 5: Put(SLOT_HER, 11 * UNIT, 7 * UNIT + 223); break;
        case 6: gC->bombs[8].fuse = KICK_FUSE_TICKS; break;
        case 7: gC->bombs[8].fuse = KICK_FUSE_TICKS - 1; break;
        default: break;
        }
        gC->events = 0;
        Go(DIR_RIGHT, 1, 1);
        CHECK_EQ(b->col, kWay[i].stops, "as far as it gets");
        CHECK_EQ(b->row, 7, "in line");
        if (kWay[i].stops == 6) {
            CHECK_EQ(b->slideT, 0, "too late: it stays");
            continue;
        }
        CHECK_EQ(gC->bombGrid[7][6], 0, "gone from there");
        CHECK_EQ(gC->bombGrid[7][b->col], 1, "and here at once");
        CHECK(b->slideC == 1 && b->slideR == 0, "that way");
        CHECK_EQ(b->slideT, (b->col - 6) * SLIDE_TICKS - 1, "seen to slide");
        CHECK(gC->events & 1 << EV_KICK, "heard");
        s = Last(MSG_SLIDE);
        CHECK(s && s->len == 5 && s->data[2] == 8 && s->data[3] == b->col &&
              s->data[4] == 7, "told of");
    }
}

/* Who may kick, and what: only near enough in line, and with the power. */
static void TestMayKick(void)
{
    Actor *a = &gC->a[SLOT_ME];
    int off, dir;

    for (off = -81; off <= 81; off++) {
        if (off > -80 && off < 80 && off) continue;
        Open(1);
        a->kick = 1;
        Put(SLOT_ME, 5 * UNIT, 7 * UNIT + off);
        Round_AddBomb(8, 6, 7, 1, 0);
        Go(DIR_RIGHT, 1, 1);
        CHECK_EQ(gC->bombs[8].col != 6, off >= -80 && off <= 80, "in line");
    }
    for (dir = 0; dir <= 5; dir++) {
        Open(1);
        gC->a[SLOT_HER].kick = 1;
        Round_AddBomb(8, 7, 7, 1, 0);
        Round_RefKick(SLOT_HER, 7, 7, dir);
        CHECK_EQ(gC->bombs[8].col != 7 || gC->bombs[8].row != 7,
                 dir >= DIR_UP && dir <= DIR_RIGHT, "one of the four ways");
        if (dir >= DIR_UP && dir <= DIR_RIGHT)
            CHECK(gC->bombs[8].slideC == kDx[dir - 1] &&
                  gC->bombs[8].slideR == kDy[dir - 1] &&
                  (gC->bombs[8].col - 7) * kDx[dir - 1] >= 0 &&
                  (gC->bombs[8].row - 7) * kDy[dir - 1] >= 0, "the right one");
    }
    Open(1);
    Round_AddBomb(8, 7, 7, 1, 0);
    nSent = 0;
    Round_RefKick(SLOT_HER, 7, 7, DIR_LEFT);
    gC->a[SLOT_HER].kick = 1;
    Round_RefKick(SLOT_HER, 6, 7, DIR_LEFT);
    Round_RefKick(SLOT_HER, 15, 7, DIR_LEFT);
    gC->a[SLOT_HER].alive = 0;
    Round_RefKick(SLOT_HER, 7, 7, DIR_LEFT);
    CHECK_EQ(gC->bombs[8].col, 7, "none of these moves it");
    CHECK_EQ(nSent, 0, "or tells anyone");
    /* one who is not the referee asks, and not in every frame */
    Open(0);
    a->kick = 1;
    Put(SLOT_ME, 5 * UNIT, 7 * UNIT);
    Round_AddBomb(8, 6, 7, 1, 0);
    Go(DIR_RIGHT, 1, 1);
    CHECK(Last(MSG_KICK) && Last(MSG_KICK)->to == HER &&
          Last(MSG_KICK)->data[3] == 6 && Last(MSG_KICK)->data[4] == 7 &&
          Last(MSG_KICK)->data[5] == DIR_RIGHT, "asks her");
    nSent = 0;
    Go(DIR_RIGHT, KICK_RETRY_TICKS - 1, 1);
    CHECK(!Last(MSG_KICK), "once");
    Go(DIR_RIGHT, 1, 1);
    CHECK(Last(MSG_KICK) != 0, "and once more");
}

/* News that a bomb slid may come before the bomb: it lies there at once.  The
 * next bomb with that number does not slide. */
static void TestSlidAhead(void)
{
    const CBomb *b = &gC->bombs[8];
    int c;

    Open(0);
    Round_SlideBomb(8, 3, 9);
    CHECK_EQ(Round_LiveBombs(), 0, "no bomb yet");
    Round_AddBomb(8, 7, 9, 1, 0);
    CHECK(b->col == 3 && b->row == 9, "where it slid to");
    CHECK(b->slideC == -1 && b->slideR == 0 && b->slideT == 4 * SLIDE_TICKS,
          "seen to slide");
    for (c = 1; c <= 13; c += 12) {             /* the ends of a row */
        Round_SlideBomb(16, c, 9);
        Round_AddBomb(16, 7, 9, 1, 0);
        CHECK(gC->bombs[16].col == c && gC->bombs[16].row == 9, "that far");
        Round_RemoveBomb(16);
    }
    Round_AddBomb(8, 7, 7, 1, 0);
    CHECK(b->col == 7 && b->row == 7 && b->slideT == 0, "the next stays");
    Round_SlideBomb(8, 9, 9);
    CHECK_EQ(b->slideT, 0, "slantwise it only jumps");
    CHECK_EQ(gC->bombGrid[9][9], 1, "there");
}

/* ---- Pickups ---- */

/* A blast burns what lies there, under the bomb too.  The screens are told of
 * the first eight; once they have looked the list starts again. */
static void TestBurns(void)
{
    int i;

    Open(1);
    memset(gC->drop, PW_BOMB + 1, sizeof(gC->drop));
    Round_AddBomb(8, 7, 7, 1, 0);
    gC->bombs[8].fuse = 1;
    Tick(1);
    CHECK_EQ(Round_LiveBombs(), 0, "blown up");
    CHECK_EQ(Round_Powerup(7, 7), PW_NONE, "burnt under it");
    CHECK_EQ(Round_Powerup(8, 7), PW_NONE, "and beside it");
    CHECK_EQ(Round_Powerup(9, 7), PW_BOMB, "not further off");
    CHECK_EQ(gC->nBurnt, 5, "all told of");
    gC->events = 0;
    for (i = 1; i <= BURN_MAX + 2; i++) Round_Burn(i, 9);
    CHECK_EQ(gC->nBurnt, BURN_MAX, "as many as there is room for");
    for (i = 0; i < BURN_MAX; i++)
        CHECK(gC->burnCell[i] == 9 * MAP_COLS + 1 + i &&
              gC->burnItem[i] == PW_BOMB, "in order");
}

static void TestPickups(void)
{
    static const unsigned char kMost[PW_KICK + 1] = {
        0, RANGE_MAX, BOMBS_MAX, SPEED_MAX, 1, 1, 1
    };
    const Actor *a = &gC->a[SLOT_ME];
    int item, i, got = 0;

    for (item = PW_FLAME; item <= PW_KICK; item++) {
        Open(1);
        memset(gC->drop, item + 1, sizeof(gC->drop));
        for (i = 0; i < 10; i++) {
            Put(SLOT_ME, (1 + i) * UNIT, 7 * UNIT + 127);
            CHECK_EQ(Round_Powerup(1 + i, 7), item, "lies there");
            Tick(1);
            CHECK_EQ(Round_Powerup(1 + i, 7), PW_NONE, "taken");
            CHECK_EQ(Last(MSG_GRANT)->data[3], 1 + i, "told of");
            got = item == PW_FLAME ? a->range : item == PW_BOMB ? a->bombsMax :
                  item == PW_SPEED ? a->speed : item == PW_SHIELD ? a->shields :
                  item == PW_PIERCE ? a->pierce : a->kick;
            if (i == 0) CHECK_EQ(got, item <= PW_BOMB ? 2 : 1, "one more");
        }
        CHECK_EQ(got, kMost[item], "and no more than that");
    }
    /* told of twice it still counts once */
    Open(0);
    memset(gC->drop, PW_FLAME + 1, sizeof(gC->drop));
    Round_Grant(SLOT_HER, 7, 7, 0);
    Round_Grant(SLOT_HER, 7, 7, 0);
    CHECK_EQ(gC->a[SLOT_HER].range, 2, "once");
    /* one who is not the referee asks for it, again after a second */
    Put(SLOT_ME, 9 * UNIT, 7 * UNIT);
    nSent = 0;
    Tick(1);
    CHECK(Last(MSG_CLAIM) && Last(MSG_CLAIM)->to == HER &&
          Last(MSG_CLAIM)->data[3] == 9 && Last(MSG_CLAIM)->data[4] == 7, "asks");
    nSent = 0;
    for (i = 1; i < CLAIM_RETRY_TICKS; i++) Tick(1);
    CHECK(!Last(MSG_CLAIM), "once");
    Tick(1);
    CHECK(Last(MSG_CLAIM) != 0, "and once more");
}

/* Two that step on one at the same moment have it by turns. */
static void TestTie(void)
{
    const Actor *a = &gC->a[SLOT_ME], *bot = &gC->a[SLOT_BOT];
    int i, mine = 0, its = 0;

    Open(1);
    memset(gC->drop, PW_FLAME + 1, sizeof(gC->drop));
    gC->a[SLOT_BOT].alive = 1;
    for (i = 0; i < 8; i++) {
        int had = a->range, its_had = bot->range;

        Put(SLOT_ME, (1 + i) * UNIT, 7 * UNIT);
        Put(SLOT_BOT, (1 + i) * UNIT, 7 * UNIT);
        Tick(1);
        mine += a->range > had;
        its += bot->range > its_had;
        gC->a[SLOT_ME].range = gC->a[SLOT_BOT].range = 1;
    }
    CHECK_EQ(mine, 4, "half of them to the first seat");
    CHECK_EQ(its, 4, "half to the other");
}

/* One shield for two players, two for more, each under a crate of its own. */
static void TestShieldCrates(void)
{
    unsigned long seed;
    int i, at[2];

    Begin(1);
    for (seed = 1; seed < 300; seed++) {
        gC->seed = seed * 2654435761UL;
        for (i = 0; i < 2; i++) {
            gC->a[SLOT_HIM].kind = (unsigned char)(i ? KIND_HUMAN : KIND_NONE);
            gC->a[SLOT_BOT].kind = KIND_NONE;
            Round_HidePowerups();
            at[0] = gC->shieldAt[0];
            at[1] = gC->shieldAt[1];
            CHECK(Map_HasBlock(at[0] % MAP_COLS, at[0] / MAP_COLS), "a crate");
            if (!i) CHECK_EQ(at[1], -1, "one for a duel");
            else CHECK(at[1] != at[0] && Map_HasBlock(at[1] % MAP_COLS,
                       at[1] / MAP_COLS), "and another");
        }
    }
}

/* ---- Places ---- */

/* Three players: each corner is left empty about as often as another. */
static void TestPlacesOfThree(void)
{
    int empty[4] = { 0, 0, 0, 0 }, n, i, round, seen;

    Begin(1);
    for (i = 0; i < 4; i++) CHECK_EQ(Round_Place(i), i, "four: in order");
    gC->a[SLOT_BOT].kind = KIND_NONE;
    for (round = 1; round <= 400; round++) {
        gC->round = (unsigned short)round;
        for (i = seen = 0; i < 4; i++) seen |= 1 << Round_Place(i);
        CHECK_EQ(seen, 15, "a corner for each");
        empty[Round_Place(SLOT_BOT)]++;
    }
    for (n = 0; n < 4; n++) CHECK(empty[n] > 60 && empty[n] < 140, "fair");
}

/* ---- Sudden death and the end ---- */

/* Ticks from now to the next wall */
static int NextWall(int most)
{
    int was = gC->closed, i;

    for (i = 1; i <= most; i++) {
        Tick(1);
        if (gC->closed != was) return i;
    }
    return -1;
}

static void TestWalls(void)
{
    short c, r;
    int i;

    Open(1);
    Put(SLOT_ME, 7 * UNIT, 7 * UNIT);
    gC->playStart = now - (SUDDEN_DEATH_TICKS - CLOSE_WARN - 1);
    CHECK_EQ(Round_Closing(&c, &r), 0, "not marked yet");
    CHECK_EQ(gC->closeFrom, CLOSE_UNSET, "nor drawn");
    Tick(1);
    CHECK(Round_Closing(&c, &r), "marked a second before");
    CHECK(gC->closeFrom < CLOSE_WAYS, "drawn");
    CHECK(Last(MSG_SYNC) != 0, "told of");
    gC->closeFrom = 0;
    for (i = 0; i < CLOSE_AHEAD; i++) {
        CHECK(Round_ClosingAt(i, &c, &r) && c == 1 + i && r == 1, "the first few");
        CHECK_EQ(Round_ClosingIn(i), CLOSE_WARN + i * CLOSE_TICKS, "and when");
    }
    CHECK_EQ(NextWall(100), CLOSE_WARN, "after two minutes");
    CHECK_EQ(gC->closed, 1, "one");
    CHECK_EQ(gC->map.tiles[1][1], TILE_WALL, "in the corner");
    for (i = 0; i < 4; i++) CHECK_EQ(NextWall(100), CLOSE_TICKS, "every half second");
    /* no faster with one out */
    gC->a[SLOT_HIM].alive = 0;
    CHECK_EQ(NextWall(100), CLOSE_TICKS, "one waits");
    CHECK_EQ(Round_ClosingIn(CLOSE_AHEAD - 1), CLOSE_AHEAD * CLOSE_TICKS,
             "the last one marked has more than half a second");
    Round_AddBomb(8, 7, 1, 1, 0);
    CHECK_EQ(NextWall(100), CLOSE_TICKS, "a tile");
    CHECK(!gC->bombs[8].on, "a bomb under it is gone");
}

/* The middle field stands a while; with bots alone in it, it does not. */
static void TestMiddle(void)
{
    static const short kRest[] = CLOSE_RESTS;
    short c, r;
    int turn, bots;

    for (turn = 0; turn < 2 * MAP_COUNT; turn++) {
        bots = turn & 1;
        Open(1);
        gC->mMap = (unsigned char)(turn / 2);
        Put(SLOT_ME, 7 * UNIT, 5 * UNIT);
        Put(SLOT_HER, 7 * UNIT, 5 * UNIT);
        gC->playStart = now - SUDDEN_DEATH_TICKS;
        Round_SetClosed(Map_CloseField() - 1);
        CHECK(Round_ClosingAt(0, &c, &r) && c == 3 && r == 4, "the last before");
        CHECK_EQ(Round_ClosingAt(1, &c, &r), 0, "no more for now");
        CHECK_EQ(NextWall(100), CLOSE_TICKS, "the last of the ring");
        if (bots) gC->a[SLOT_ME].kind = gC->a[SLOT_HER].kind =
                  gC->a[SLOT_HIM].kind = KIND_BOT;
        /* the first of the middle is a pillar */
        Tick(1);
        CHECK_EQ(Round_ClosingAt(1, &c, &r), bots, "marked at once, or later");
        if (bots) {
            CHECK_EQ(NextWall(100), CLOSE_WARN, "a second later");
            continue;
        }
        CHECK_EQ(NextWall(kRest[gC->mMap] - CLOSE_WARN - 2), -1, "a rest");
        CHECK_EQ(Round_ClosingAt(1, &c, &r), 0, "not marked yet");
        Tick(1);
        CHECK(Round_ClosingAt(1, &c, &r) && c == 5 && r == 4, "marked");
        CHECK_EQ(Round_ClosingAt(0, &c, &r), 0, "the pillar is not");
        CHECK_EQ(NextWall(100), CLOSE_WARN, "and on");
        CHECK_EQ(NextWall(100), CLOSE_TICKS, "as before");
    }
}

/* The walls never start where most still stand, and every corner and way
 * gets its turn. */
static void TestCorner(void)
{
    static const short kAt[4][2] = { { 1, 1 }, { 13, 1 }, { 1, 11 }, { 13, 11 } };
    int most, i, seen;

    for (most = 0; most <= 4; most++) {
        for (i = 1, seen = 0; i <= 200; i++) {
            Open(1);
            gC->a[SLOT_BOT].alive = 1;
            /* two in one corner and one in the next, or one in each */
            Put(SLOT_ME, kAt[most & 3][0] * UNIT, kAt[most & 3][1] * UNIT);
            if (most < 4) {
                Put(SLOT_HER, gC->a[SLOT_ME].x, gC->a[SLOT_ME].y);
                Put(SLOT_HIM, kAt[(most + 1) & 3][0] * UNIT,
                    kAt[(most + 1) & 3][1] * UNIT);
                Put(SLOT_BOT, gC->a[SLOT_HIM].x, 7 * UNIT);
                gC->a[SLOT_BOT].alive = 0;
            } else {
                Put(SLOT_HER, 13 * UNIT, UNIT);
                Put(SLOT_HIM, UNIT, 11 * UNIT);
                Put(SLOT_BOT, 13 * UNIT, 11 * UNIT);
            }
            gC->seed = (unsigned long)i * 7919;
            gC->playStart = now - SUDDEN_DEATH_TICKS;
            Tick(1);
            CHECK(gC->closeFrom < CLOSE_WAYS, "drawn");
            seen |= 1 << gC->closeFrom;
        }
        CHECK_EQ(seen, most == 4 ? 0xFF : 0xFF & ~(0x11 << most), "the corners");
    }
}

static void TestClockCaps(void)
{
    static const long kLeft[4] = { SUDDEN_DEATH_TICKS, OUT_TICKS, OUT_TICKS,
                                   CLOSE_WARN };
    int out, i;

    for (out = 0; out < 4; out++) {
        long left;

        Open(1);
        gC->a[SLOT_BOT].alive = 1;
        gC->a[SLOT_BOT].kind = KIND_HUMAN;      /* a fourth who stays */
        gC->a[SLOT_BOT].ip = HIM;
        if (out == 3) {
            gC->a[SLOT_ME].kind = gC->a[SLOT_BOT].kind = KIND_BOT;
            gC->a[SLOT_ME].x = 7 * UNIT;
        }
        if (out > 0) gC->a[SLOT_HER].alive = 0;
        if (out > 1) gC->a[SLOT_HIM].alive = 0;
        nSent = 0;
        for (i = 0; i < 31; i++) Tick(1);
        left = SUDDEN_DEATH_TICKS - (now - gC->playStart);
        if (out) CHECK(left <= kLeft[out] && left > kLeft[out] - 31, "comes nearer");
        else CHECK_EQ(now - gC->playStart > 30, 1, "or runs as it did");
        CHECK_EQ(Last(MSG_SYNC) != 0, out != 0, "told of");
    }
}

/* What one does is told, however late the clock. */
static void TestPositionsGo(void)
{
    int i;

    Open(0);
    nSent = 0;
    Session_Taunt(0);
    for (i = 0; i < 40; i++) Tick(1);
    CHECK(Count(MSG_POS, HER) + Count(MSG_POS, HIM) > 0, "told where");
}

/* One left: a second and a half for what is still burning, then the point. */
static void TestWinner(void)
{
    const Sent *s;
    int i;

    Open(1);
    gC->a[SLOT_HER].alive = gC->a[SLOT_HIM].alive = 0;
    nSent = 0;
    for (i = 0; i < ROUND_SETTLE_TICKS; i++) {
        Tick(1);
        CHECK_EQ(gC->phase, PHASE_PLAY, "not yet");
    }
    Tick(1);
    CHECK_EQ(gC->phase, PHASE_SCORE, "over");
    CHECK_EQ(gC->winner, SLOT_ME, "mine");
    CHECK_EQ(gC->scores[SLOT_ME], 1, "a point");
    s = Last(MSG_END);
    CHECK(s && s->data[2] == 0 && s->data[3] == SLOT_ME && s->data[4] == 1 &&
          s->data[8] == 0 && s->len == END_BYTES && s->data[34] == 0xE, "told of");
    CHECK_EQ(Round_Why(SLOT_ME), WHY_NONE, "nothing to explain");
    /* nobody left: a draw, and no point */
    Open(1);
    gC->a[SLOT_HER].alive = gC->a[SLOT_HIM].alive = gC->a[SLOT_ME].alive = 0;
    for (i = 0; i <= ROUND_SETTLE_TICKS; i++) Tick(1);
    CHECK_EQ(gC->winner, WINNER_DRAW, "a draw");
    for (i = 0; i < 4; i++) CHECK_EQ(gC->scores[i], 0, "no point");
}

/* Two under one wall: those out before, or by a flame, have no part in it. */
static void TestWalledWhom(void)
{
    int seed, flame, won[2];

    won[0] = won[1] = 0;
    for (seed = 1; seed <= 20; seed++) {
        for (flame = 0; flame <= 1; flame++) {
            Open(1);
            gC->seed = (unsigned long)seed * 2654435761UL;
            gC->knocks[SLOT_BOT] = 9;       /* out long ago, on a tile since */
            Put(SLOT_BOT, UNIT, UNIT);      /* walled, with most knockouts */
            gC->a[SLOT_HIM].alive = 0;
            Put(SLOT_HIM, 2 * UNIT, UNIT);
            gC->knocks[SLOT_HIM] = 9;
            Round_SetClosed(2);
            Put(SLOT_ME, 3 * UNIT, UNIT);
            if (flame) Put(SLOT_HER, UNIT, 2 * UNIT);
            else Put(SLOT_HER, 3 * UNIT, UNIT);
            Round_SetClosed(3);
            gC->a[SLOT_HER].alive = 0;
            Tick(1);
            CHECK(!gC->a[SLOT_ME].alive, "crushed");
            while (gC->phase == PHASE_PLAY) Tick(1);
            if (flame) {
                CHECK_EQ(gC->winner, WINNER_DRAW, "one alone under it: a draw");
                continue;
            }
            CHECK(gC->winner == SLOT_ME || gC->winner == SLOT_HER, "one of the two");
            CHECK_EQ(Round_Why(gC->winner), WHY_LOT, "by lot");
            won[gC->winner == SLOT_HER]++;
        }
    }
    CHECK(won[0] > 3 && won[1] > 3, "either may win");
}

/* Two against two: a partner's knockout is none, the round is over when one
 * side is left, and both of it get the point. */
static void TestTeams(void)
{
    int i;

    Open(1);
    for (i = 0; i < 4; i++) CHECK_EQ(Round_Team(i), i, "each for itself");
    gC->mTeams = 1;
    for (i = 0; i < 4; i++) CHECK_EQ(Round_Team(i), i > 1, "two and two");
    gC->a[SLOT_BOT].alive = 1;
    Round_Knock(SLOT_ME, SLOT_HER, SLOT_HER);
    CHECK_EQ(gC->knocks[SLOT_HER], 0, "not for a partner");
    CHECK_EQ(gC->by[SLOT_ME], SLOT_HER, "but it is told");
    Round_Knock(SLOT_HIM, SLOT_HER, SLOT_HER);
    CHECK_EQ(gC->knocks[SLOT_HER], 1, "for one of the others");
    for (i = 0; i < 2 * ROUND_SETTLE_TICKS; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_PLAY, "one of each side: it goes on");
    gC->a[SLOT_HIM].alive = 1;
    Round_Kill(SLOT_HER);
    for (i = 0; i <= ROUND_SETTLE_TICKS; i++) Tick(1);
    CHECK_EQ(gC->phase, PHASE_SCORE, "one side left");
    CHECK(Round_Team(gC->winner) == 1, "won");
    CHECK(gC->scores[SLOT_HIM] == 1 && gC->scores[SLOT_BOT] == 1 &&
          gC->scores[SLOT_ME] == 0 && gC->scores[SLOT_HER] == 0, "a point for both");
}

/* What put a winner ahead of whoever was walled in with it. */
static void TestWhy(void)
{
    static const struct {
        unsigned char knocks[4], crates[4], why, rival, than;
    } kCase[] = {
        { { 2, 0, 1, 0 }, { 0, 9, 9, 0 }, WHY_KNOCKS, 2, 1 },
        { { 2, 1, 0, 0 }, { 0, 9, 9, 0 }, WHY_KNOCKS, 1, 1 },
        { { 2, 0, 0, 5 }, { 0, 0, 0, 0 }, WHY_KNOCKS, 0, 0 },    /* 3 was not there */
        { { 1, 0, 1, 0 }, { 5, 9, 4, 0 }, WHY_CRATES, 2, 4 },
        { { 1, 1, 0, 0 }, { 5, 4, 9, 0 }, WHY_CRATES, 1, 4 },
        { { 1, 0, 1, 0 }, { 4, 9, 4, 0 }, WHY_LOT, 2, 4 },
        { { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, WHY_LOT, 0, 0 }
    };
    unsigned char m[TALLY_LEN];
    int i, k;

    for (i = 0; i < (int)(sizeof(kCase) / sizeof(kCase[0])); i++) {
        Open(1);
        for (k = 0; k < 3; k++) Put(k, UNIT, UNIT);
        Round_SetClosed(1);
        for (k = 0; k < 4; k++) gC->a[k].alive = 0;
        memcpy(gC->knocks, kCase[i].knocks, 4);
        memcpy(gC->crates, kCase[i].crates, 4);
        CHECK_EQ(Round_Why(0), kCase[i].why, "why");
        Tally_Close(0);
        Tally_Put(m);
        CHECK(m[20] == (kCase[i].why | (kCase[i].rival << 4)) &&
              m[21] == kCase[i].than, "than whom, and by what figure");
        CHECK(m[22] == CAUGHT_NONE && m[29] == CAUGHT_NONE, "nobody was told of");
        m[22] = CAUGHT_WALL;
        m[23] = m[29] = 3;
        m[26] = 4;
        Tally_Get(m);
        CHECK(gC->tally.by[0] == CAUGHT_WALL && gC->tally.by[1] == 3 &&
              gC->tally.chain[3] == 3 && gC->tally.chain[0] == CAUGHT_NONE,
              "who by and through whom");
        CHECK_EQ(Round_Why(WINNER_DRAW), WHY_NONE, "nobody won");
        CHECK_EQ(Round_Why(4), WHY_NONE, "nobody won");
        Put(1, 7 * UNIT, 7 * UNIT);
        Put(2, 7 * UNIT, 7 * UNIT);
        CHECK_EQ(Round_Why(0), WHY_NONE, "nobody was walled in with it");
    }
}

/* The marks of what is coming: a bomb about to go off, and whatever its fire
 * will set off, however long that one's own fuse. */
static void TestDanger(void)
{
    TileBits ends[MAP_ROWS], fire[MAP_ROWS];
    int r;

    Open(1);
    Round_AddBomb(8, 7, 7, 2, 0);
    Round_AddBomb(9, 9, 7, 2, 0);
    Round_AddBomb(10, 1, 1, 2, 0);
    gC->bombs[8].fuse = DANGER_TICKS + 1;
    gC->bombs[9].fuse = gC->bombs[10].fuse = FUSE_TICKS;
    Round_Danger(ends, fire);
    for (r = 0; r < MAP_ROWS; r++) CHECK_EQ(ends[r], 0, "none due yet");
    gC->bombs[8].fuse = DANGER_TICKS;
    Round_Danger(ends, fire);
    CHECK_EQ(ends[5], (1 << 7) | (1 << 9), "both upper ends");
    CHECK_EQ(ends[9], (1 << 7) | (1 << 9), "both lower ends");
    CHECK_EQ(ends[7], (1 << 5) | (1 << 9) | (1 << 7) | (1 << 11), "across");
    CHECK_EQ(ends[1], 0, "not the one out of its reach");
    CHECK_EQ(fire[7], 0xFE0, "all of the row, 5 to 11");
    for (r = 0; r < MAP_ROWS; r++) {
        if (r == 7) continue;
        CHECK_EQ(fire[r], r >= 5 && r <= 9 ? (1 << 7) | (1 << 9) : 0,
                 "both columns");
    }
    gC->bombs[8].fuse = FUSE_TICKS;         /* now against the list's order */
    gC->bombs[9].fuse = DANGER_TICKS;
    Round_Danger(ends, fire);
    CHECK_EQ(fire[7], 0xFE0, "the later one sets off the earlier");
}

/* The last card's awards: only to one who alone earned them. */
static void TestAwards(void)
{
    int i;

    for (i = 0; i < MAX_PLAYERS; i++) gC->a[i].kind = KIND_BOT;
    Tally_New();
    for (i = 0; i < MAX_PLAYERS; i++)
        CHECK_EQ(Tally_Award(i), AWARD_NONE, "nothing done, nothing earned");
    gC->tally.matchKnocks[0] = 3;
    gC->tally.matchKnocks[1] = 1;
    gC->tally.matchKnocks[3] = 1;
    gC->tally.matchCrates[0] = gC->tally.matchCrates[1] = 9;
    gC->tally.matchCrates[2] = 12;
    CHECK_EQ(Tally_Award(0), AWARD_BLASTER, "most knocked out");
    CHECK_EQ(Tally_Award(2), AWARD_CRATES, "most crates");
    CHECK_EQ(Tally_Award(1), AWARD_NONE, "second at both");
    gC->tally.matchKnocks[1] = 3;
    CHECK_EQ(Tally_Award(1), AWARD_NONE, "not with as many as the first");
    gC->tally.matchKnocks[1] = 1;
    gC->tally.matchCrates[2] = 9;
    CHECK_EQ(Tally_Award(2), AWARD_GENTLE, "alone in harming nobody");
    gC->a[2].kind = KIND_NONE;
    CHECK_EQ(Tally_Award(2), AWARD_NONE, "not playing");
    gC->tally.matchKnocks[1] = 3;
    CHECK_EQ(Tally_Award(0), AWARD_NONE, "a tie earns nothing");
    gC->tally.first = 2;
    CHECK_EQ(Tally_Award(1), AWARD_FIRST, "first blood");
    gC->tally.matchOwn[0] = 1;
    CHECK_EQ(Tally_Award(0), AWARD_NONE, "once by his own bomb is no habit");
    gC->tally.matchOwn[0] = 2;
    CHECK_EQ(Tally_Award(0), AWARD_OWN, "twice is");
    Tally_New();
    gC->counted = 0;
    gC->mTeams = 0;
    Round_Knock(1, 1, 1);
    CHECK_EQ(gC->tally.first, 0, "his own bomb knocks nobody else out");
    Round_Knock(3, 2, 2);
    CHECK_EQ(gC->tally.first, 2 + 1, "the first of the match");
    Round_Knock(2, 0, 0);
    CHECK_EQ(gC->tally.first, 2 + 1, "not the next");
    Tally_New();
    for (i = 1; i <= 3; i++) {                  /* and counted round by round */
        memset(gC->by, CAUGHT_NONE, sizeof(gC->by));
        gC->by[1] = 1;
        gC->by[3] = 1;
        Tally_Close(0);
        CHECK_EQ(gC->tally.matchOwn[1], i, "his own bomb");
        CHECK_EQ(gC->tally.matchOwn[3], 0, "another's");
    }
    Tally_New();
}

/* ---- Players of other machines ---- */

/* An error in where one is shown is made good in six ticks, a large one at
 * once, and it never goes past. */
static void TestShown(void)
{
    const Actor *a = &gC->a[SLOT_HER];
    int dir, i;

    for (dir = 1; dir <= 4; dir++) {
        int x = 7 * UNIT + kDx[dir - 1] * 60, y = 7 * UNIT + kDy[dir - 1] * 60;
        int far = 60;

        Open(1);
        Put(SLOT_HER, 7 * UNIT, 7 * UNIT);
        gC->a[SLOT_HER].tx = (short)x;
        gC->a[SLOT_HER].ty = (short)y;
        for (i = 0; i < 40 && (a->x != x || a->y != y); i++) {
            int left;

            Tick(1);
            left = (x - a->x) * kDx[dir - 1] + (y - a->y) * kDy[dir - 1];
            CHECK(left >= 0 && left < far, "nearer each time, never past");
            if (i == 0) CHECK_EQ(left, 50, "a sixth of the way");
            far = left;
        }
        CHECK(i < 40, "there");
        gC->a[SLOT_HER].tx = (short)(a->x + kDx[dir - 1] * (2 * UNIT + 1));
        gC->a[SLOT_HER].ty = (short)(a->y + kDy[dir - 1] * (2 * UNIT + 1));
        Tick(1);
        CHECK(a->x == a->tx && a->y == a->ty, "too far to walk");
    }
}

/* No news: it walks on as it did for 24 ticks, then waits. */
static void TestWalksOn(void)
{
    const Actor *a = &gC->a[SLOT_HER];
    unsigned char m[8];
    int dir, i;

    for (dir = 1; dir <= 4; dir++) {
        Open(1);
        Put(SLOT_HER, 7 * UNIT, 7 * UNIT);
        NetWire_PutU16(m, ROUND);
        m[2] = SLOT_HER;
        m[3] = (unsigned char)(dir | POS_WALKS);
        NetWire_PutU16(m + 4, 7 * UNIT);
        NetWire_PutU16(m + 6, 7 * UNIT);
        Hear(HER, MSG_POS, m, 8);
        for (i = 0; i < 40; i++) Tick(1);
        CHECK_EQ(a->x, (7 + 2 * kDx[dir - 1]) * UNIT, "two tiles on");
        CHECK_EQ(a->y, (7 + 2 * kDy[dir - 1]) * UNIT, "two tiles on");
        CHECK(a->moving, "seen to walk");
    }
}

int main(void)
{
    TestSpeed();
    TestStops();
    TestLongFrame();
    TestPlacing();
    TestFuse();
    TestShapes();
    TestAwards();
    TestDanger();
    TestTouch();
    TestShield();
    TestWhose();
    TestKnockedOnce();
    TestLeaves();
    TestGhostBomb();
    TestKicked();
    TestMayKick();
    TestSlidAhead();
    TestPickups();
    TestTie();
    TestBurns();
    TestShieldCrates();
    TestPlacesOfThree();
    TestWalls();
    TestMiddle();
    TestCorner();
    TestClockCaps();
    TestPositionsGo();
    clockFrom = LATE;
    TestClockCaps();
    TestPositionsGo();
    clockFrom = 10000;
    TestWinner();
    TestWalledWhom();
    TestTeams();
    TestWhy();
    TestShown();
    TestWalksOn();
    return TEST_RESULT();
}
