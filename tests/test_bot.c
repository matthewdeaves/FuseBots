/*
 * test_bot.c -- What a robot thinks of a tile: who is near, who is a friend,
 * and whether a bomb there would shut it, or a rival, in.  That it plays well is
 * skill.c's to say.  bot.c is included, for its static functions.
 */
#include "one_machine.h"
#define Bot_Think Real_Think
#define Bot_Plan Real_Plan
#define Bot_Replan Real_Replan
#define Bot_Steer Real_Steer
#define Bot_Reset Real_Reset
void Real_Steer(int slot, short dt, signed char *dx, signed char *dy,
                unsigned char *bomb);
#include "../src/bot.c"
#include <stdlib.h>

/* The middle field bare, all four alive in it, each at its cell. */
static void Field(int teams, int level)
{
    int c, r;

    Begin(1);
    gC->mTeams = (unsigned char)teams;
    gC->mBotLevel = (unsigned char)level;
    for (r = 1; r <= MAP_ROWS - 2; r++) {
        for (c = 1; c <= MAP_COLS - 2; c++) {
            if (gC->map.tiles[r][c] == TILE_BLOCK)
                gC->map.tiles[r][c] = TILE_FLOOR;
        }
    }
    memset(gC->drop, PW_NONE + 1, sizeof(gC->drop));
    Bot_Reset();
    gC->plan.press = 0;
}

static void Stand(int slot, int col, int row)
{
    Actor *a = &gC->a[slot];

    a->x = a->tx = (short)(col * UNIT);
    a->y = a->ty = (short)(row * UNIT);
}

/* Counted in whole tiles from the tile most of a rival is on. */
static void TestNearest(void)
{
    int i, k, col, row, x, y, d, near;
    unsigned long h = 1;

    Field(0, 1);
    for (k = 0; k < 4000; k++) {
        h = (h * 69069UL + 1) & 0xFFFFFFFFUL;
        col = 1 + (int)((h >> 8) % 13);
        row = 1 + (int)((h >> 16) % 11);
        near = 30;
        for (i = 0; i < MAX_PLAYERS; i++) {
            h = (h * 69069UL + 1) & 0xFFFFFFFFUL;
            x = UNIT + (int)((h >> 8) % (12 * UNIT + 1));
            h = (h * 69069UL + 1) & 0xFFFFFFFFUL;
            y = UNIT + (int)((h >> 8) % (10 * UNIT + 1));
            gC->a[i].x = (short)x;
            gC->a[i].y = (short)y;
            if (i == SLOT_BOT) continue;
            d = abs(col - (x + UNIT / 2) / UNIT) + abs(row - (y + UNIT / 2) / UNIT);
            if (d < near) near = d;
        }
        CHECK_EQ(NearestRival(SLOT_BOT, col, row, 0), near, "tiles to go");
    }
    for (i = 0; i < 3; i++) gC->a[i].alive = 0;
    CHECK_EQ(NearestRival(SLOT_BOT, 5, 5, 0), 30, "nobody");
}

/* A partner is neither counted nor hunted, and no bomb is meant for it. */
static void TestFriends(void)
{
    int teams, blocks, enemy, ok;

    for (teams = 0; teams <= 1; teams++) {
        Field(teams, 2);
        Stand(SLOT_BOT, 1, 1);
        Stand(SLOT_HIM, 2, 1);          /* the partner, when there are teams */
        Stand(SLOT_ME, 9, 1);
        Stand(SLOT_HER, 13, 11);
        CHECK_EQ(NearestRival(SLOT_BOT, 1, 1, 0), teams ? 8 : 1, "the nearest");
        CHECK_EQ(NearestRival(SLOT_BOT, 1, 1, 1), teams ? 8 : 1, "to hunt");
        CHECK_EQ(Hunts(SLOT_BOT, SLOT_HIM), !teams, "hunted");
        CHECK(Hunts(SLOT_BOT, SLOT_ME) && !Hunts(SLOT_BOT, SLOT_BOT), "others");
        CHECK_EQ(EnemyAt(SLOT_BOT, MAP_COLS + 2), !teams, "in the way");
        CHECK(EnemyAt(SLOT_BOT, MAP_COLS + 9), "a rival is");
        blocks = enemy = 0;
        ok = Aim(SLOT_BOT, 1, 1, &blocks, &enemy);
        CHECK_EQ(ok, !teams, "not over a partner");
        CHECK_EQ(enemy, !teams, "a hit");
        Stand(SLOT_HIM, 5, 5);
        CHECK(Aim(SLOT_BOT, 1, 1, &blocks, &enemy), "once it is away");
        gC->a[SLOT_HIM].alive = 0;
        Stand(SLOT_HIM, 2, 1);
        CHECK(Aim(SLOT_BOT, 1, 1, &blocks, &enemy), "or out");
    }
}

/* From a bomb in the corner down a lane with crates round it: one safe tile at
 * its end, which a hard robot with a rival near does not trust, or two. */
static void TestWaysOut(void)
{
    int level, near, corner = MAP_COLS + 1;

    for (level = 0; level <= 2; level++) {
        for (near = 0; near <= 1; near++) {
            Field(0, level);
            Stand(SLOT_BOT, 1, 1);
            Stand(SLOT_ME, near ? 3 : 11, 3);
            Stand(SLOT_HER, 13, 11);
            Stand(SLOT_HIM, 13, 9);
            gC->map.tiles[1][2] = TILE_BLOCK;
            gC->map.tiles[2][1] = TILE_FLOOR;
            gC->map.tiles[3][1] = TILE_FLOOR;
            gC->map.tiles[4][1] = TILE_BLOCK;
            gC->map.tiles[3][2] = TILE_BLOCK;
            CHECK_EQ(CanEscape(&gC->a[SLOT_BOT], corner), level < 2 || !near,
                     "one safe tile");
            gC->map.tiles[3][2] = TILE_FLOOR;
            CHECK(CanEscape(&gC->a[SLOT_BOT], corner), "more than one");
        }
    }
    gC->map.tiles[2][1] = TILE_BLOCK;
    CHECK(!CanEscape(&gC->a[SLOT_BOT], corner), "none");
}

/* A bomb that leaves a rival no way out is worth more, to a hard robot. */
static void TestTrap(void)
{
    int level;

    for (level = 1; level <= 2; level++) {
        Field(0, level);
        Stand(SLOT_ME, 1, 1);
        Stand(SLOT_BOT, 2, 1);
        Stand(SLOT_HER, 13, 11);
        Stand(SLOT_HIM, 13, 9);
        CHECK_EQ(HitWorth(SLOT_BOT, MAP_COLS + 2), level < 2 ? 70 : 80, "it runs");
        gC->map.tiles[2][1] = TILE_BLOCK;
        CHECK_EQ(HitWorth(SLOT_BOT, MAP_COLS + 2), level < 2 ? 70 : 120, "shut in");
    }
}

/* Off the line of the next tile it goes back to it first; a little off, on. */
static void TestSteer(void)
{
    static const struct { short x, y, tc, tr; int dx, dy; } kCase[] = {
        { 1 * UNIT, 1 * UNIT, 2, 1, 1, 0 },
        { 1 * UNIT, 1 * UNIT, 1, 2, 0, 1 },
        { 1 * UNIT + 90, 1 * UNIT, 1, 2, -1, 0 },   /* a third of a tile off */
        { 1 * UNIT, 1 * UNIT + 90, 2, 1, 0, -1 },
        { 1 * UNIT + 200, 1 * UNIT, 2, 1, 1, 0 }
    };
    signed char dx, dy;
    unsigned char bomb;
    Actor *a;
    Bot *b;
    int i;

    for (i = 0; i < (int)(sizeof(kCase) / sizeof(kCase[0])); i++) {
        Field(0, 1);
        a = &gC->a[SLOT_BOT];
        a->x = kCase[i].x;
        a->y = kCase[i].y;
        b = &gC->bot[SLOT_BOT];
        b->path[0] = (unsigned char)(kCase[i].tr * MAP_COLS + kCase[i].tc);
        b->pos = 0;
        b->len = 1;
        Bot_Steer(SLOT_BOT, 1, &dx, &dy, &bomb);
        CHECK_EQ(dx, kCase[i].dx, "across");
        CHECK_EQ(dy, kCase[i].dy, "down");
    }
}

/* The times of the blasts worked out from nothing: what the numbers kept from
 * frame to frame have to say too. */
static void PlainDanger(unsigned char *d)
{
    unsigned char arm[4];
    int i, k, pass, t, c, n = Round_LiveBombs();

    memset(d, 0, MAP_CELLS);
    for (i = 0; i < MAP_CELLS; i++)
        if (gC->flameT[i / MAP_COLS][i % MAP_COLS]) d[i] = 1;
    for (pass = 0; pass < (Level() > 0 ? 4 : 1); pass++) {
        for (k = 0; k < n; k++) {
            const CBomb *b = &gC->bombs[gC->live[k]];

            c = b->row * MAP_COLS + b->col;
            t = b->fuse > 0 ? b->fuse / 4 + 1 : 1;
            if (pass) {
                if (d[c] >= t) continue;
                t = d[c];
            }
            Arms(b, arm);
            for (i = 0; i < MAP_CELLS; i++) {
                if ((i == c || Hit(arm, (short)(i % MAP_COLS - b->col),
                                   (short)(i / MAP_COLS - b->row))) &&
                    (!d[i] || t < d[i])) d[i] = (unsigned char)t;
            }
        }
    }
    if (gC->closeFrom != CLOSE_UNSET) MarkClosing(d);
}

/* dt ticks pass: fuses and flames burn down, and a bomb goes off. */
static void FadeAll(int dt)
{
    int i, lit;

    for (i = 0; i < MAX_BOMBS; i++) {
        CBomb *b = &gC->bombs[i];

        if (!b->on) continue;
        if (b->fuse > 0) {
            b->fuse = (short)(b->fuse - dt);
            continue;
        }
        gC->flameT[b->row][b->col] = FLAME_TICKS;
        gC->lit |= (unsigned short)(1 << b->row);
        Round_RemoveBomb(i);
    }
    for (i = 0; i < MAP_CELLS; i++) {
        unsigned char *left = &gC->flameT[i / MAP_COLS][i % MAP_COLS];

        lit = *left;
        *left = (unsigned char)(lit > dt ? lit - dt : 0);
        if (lit && !*left) gC->dangerKind = 0;      /* as FadeRow does */
    }
}

static void TestDanger(void)
{
    unsigned char plain[MAP_CELLS], got[MAP_CELLS];
    int level, f, i, dt, kept = 0, seen = 0;
    unsigned long h = 7;

    for (level = 0; level < 3; level++) {
        Field(0, level);
        for (f = 0; f < 6000; f++) {
            h = (h * 69069UL + 1) & 0xFFFFFFFFUL;
            dt = 1 + (int)((h >> 9) % 4);
            i = (int)((h >> 12) % MAX_BOMBS);
            if ((h >> 20) % 12 == 0 && !gC->bombs[i].on)
                Round_AddBomb(i, 1 + (int)((h >> 5) % 13),
                              1 + (int)((h >> 24) % 11), 1 + i % 5, i & 1);
            if ((h >> 20) % 61 == 0) gC->closeFrom ^= CLOSE_UNSET;
            if ((h >> 20) % 97 == 0 && gC->bombs[i].on)     /* put right */
                gC->bombs[i].fuse = (short)(1 + (h >> 26));
            gC->dangerOk = 0;
            FadeAll(dt);
            Danger();
            for (i = 0; i < MAP_CELLS; i++) got[i] = DUE(i);
            PlainDanger(plain);
            CHECK(memcmp(got, plain, MAP_CELLS) == 0, "the same times");
            for (i = 0; i < MAP_CELLS; i++) seen += plain[i] > 1;
            kept += gC->dangerKind == DANGER_RANKED;
        }
    }
    CHECK(seen > 100000 && kept > 3000, "it was tried");
}

int main(void)
{
    TestDanger();
    TestNearest();
    TestFriends();
    TestWaysOut();
    TestTrap();
    TestSteer();
    return TEST_RESULT();
}
