/*
 * test_tilemap.c -- The three maps are fair and the same on every machine,
 * and sudden death takes every tile of them once (tilemap.c).
 */
#include "core.h"
#include "tilemap.h"
#include "test_util.h"
#include <string.h>

void Net_Out(unsigned long ip, unsigned char type, const void *data, int len)
{
    (void)ip;
    (void)type;
    (void)data;
    (void)len;
}

/* Nobody has the better corner: each map is its own mirror image both ways,
 * and from each corner there are two ways to go. */
static void TestFair(void)
{
    int map, r, c, k;

    for (map = 0; map < MAP_COUNT; map++) {
        for (r = 0; r < MAP_ROWS; r++) {
            const char *row = Map_Row(map, r), *other = Map_Row(map, MAP_ROWS - 1 - r);

            CHECK(!strcmp(row, other), "the same from above and below");
            for (c = 0; c < MAP_COLS; c++)
                CHECK(row[c] == row[MAP_COLS - 1 - c], "and from both sides");
        }
        TileMap_Load(map);
        for (k = 0; k < MAX_PLAYERS; k++) {
            short sc = TileMap_GetSpawnCol((short)k), sr = TileMap_GetSpawnRow((short)k);

            CHECK(Map_Row(map, sr)[sc] == 'S', "a corner to start from");
            CHECK(!Round_Solid(sc, sr), "stands on floor");
            CHECK(!Round_Solid(sc == 1 ? 2 : sc - 1, sr) &&
                  !Round_Solid(sc, sr == 1 ? 2 : sr - 1), "two ways to go");
        }
    }
    /* two players start as far apart as can be */
    CHECK(TileMap_GetSpawnCol(0) != TileMap_GetSpawnCol(1) &&
          TileMap_GetSpawnRow(0) != TileMap_GetSpawnRow(1), "opposite corners");
}

/* What is loaded is what the text says, and nothing lies beyond the edge. */
static void TestLoad(void)
{
    static const char kText[] = ".#+";      /* by TILE_ number */
    int map, r, c, blocks, seq = gC->tileSeq;

    for (map = 0; map < MAP_COUNT; map++) {
        TileMap_Load(map);
        CHECK_EQ(gC->tileSeq, ++seq, "a loaded map is told of");
        for (r = -1, blocks = 0; r <= MAP_ROWS; r++) {
            for (c = -1; c <= MAP_COLS; c++) {
                int in = r >= 0 && r < MAP_ROWS && c >= 0 && c < MAP_COLS;
                char want;

                if (!in) {
                    CHECK(!Map_HasBlock(map, c, r), "no crate outside");
                    CHECK(Round_Solid(c, r), "outside is solid");
                    continue;
                }
                want = Map_Row(map, r)[c] == 'S' ? '.' : Map_Row(map, r)[c];
                CHECK(kText[TileMap_Get()->tiles[r][c]] == want, "the tile");
                CHECK_EQ(Map_HasBlock(map, c, r), want == '+', "a crate");
                blocks += want == '+';
            }
        }
        CHECK(blocks > 50, "crates to open");
        CHECK_EQ(Map_Theme(map), map, "a look of its own");
        CHECK(Map_Name(map)[0] != 0, "a name");
    }
    CHECK(strcmp(Map_Name(0), Map_Name(1)) && strcmp(Map_Name(1), Map_Name(2)),
          "names that differ");
}

/* A number from outside that is no map must not reach past the table. */
static void TestNoSuchMap(void)
{
    static const int kBad[4] = { -1, -30000, MAP_COUNT, 30000 };
    int i, r, c;

    for (i = 0; i < 4; i++) {
        CHECK(!Map_HasBlock(kBad[i], 4, 1), "no crates");
        CHECK(Map_Row(kBad[i], 1) == Map_Row(0, 1), "the first map's text");
        CHECK(kBad[i] == MAP_ALL ? strcmp(Map_Name(MAP_ALL), "All in turn") == 0
                                 : Map_Name(kBad[i]) == Map_Name(0), "and name");
        CHECK_EQ(Map_Theme(kBad[i]), 0, "and look");
        CHECK_EQ(Map_Crc(kBad[i]), 0, "but not its sum");
        TileMap_Load(1);
        TileMap_Load(kBad[i]);
        for (r = 0; r < MAP_ROWS; r++)
            for (c = 0; c < MAP_COLS; c++)
                CHECK_EQ(gC->map.tiles[r][c] == TILE_BLOCK, Map_HasBlock(0, c, r),
                         "the first map is loaded");
    }
}

/* Two versions play together only if these are the same in both. */
static void TestSums(void)
{
    static const unsigned short kSum[MAP_COUNT] = { 0xD2B7, 0xA746, 0xF0CE };
    int map;

    for (map = 0; map < MAP_COUNT; map++)
        CHECK_EQ(Map_Crc(map), kSum[map], "a map as protocol 7 knows it");
}

/* The walls of sudden death: every tile inside the border once, each beside
 * the last, from a corner to the middle, whichever corner and way round. */
static void TestSpiral(void)
{
    unsigned char seen[MAP_ROWS][MAP_COLS];
    int from, i, c, r, wasC, wasR, across;

    CHECK_EQ(Map_CloseCount(), 13 * 11, "all inside the border");
    for (from = 0; from < CLOSE_WAYS; from++) {
        memset(seen, 0, sizeof(seen));
        wasC = from & 1 ? MAP_COLS - 1 : 0;
        wasR = from & 2 ? MAP_ROWS - 2 : 1;
        for (i = 0; i < Map_CloseCount(); i++) {
            Map_CloseCell(from, i, &c, &r);
            CHECK(c > 0 && c < MAP_COLS - 1 && r > 0 && r < MAP_ROWS - 1,
                  "inside");
            CHECK(!seen[r][c], "once");
            seen[r][c] = 1;
            CHECK_EQ((c - wasC) * (c - wasC) + (r - wasR) * (r - wasR), 1,
                     "beside the last");
            across = r == wasR;
            if (i == 1) CHECK_EQ(across, !(from & 4), "which way round");
            if (i == Map_CloseField() - 1)
                CHECK(!seen[4][4] && !seen[8][10] && seen[3][3] && seen[9][11],
                      "the middle field is left");
            wasC = c;
            wasR = r;
        }
        Map_CloseCell(from, Map_CloseCount(), &c, &r);
        CHECK(c == MAP_COLS / 2 && r == MAP_ROWS / 2, "past the end: the middle");
    }
    CHECK_EQ(Map_CloseCount() - Map_CloseField(), 7 * 5, "seven by five");
}

int main(void)
{
    TestFair();
    TestLoad();
    TestNoSuchMap();
    TestSums();
    TestSpiral();
    return TEST_RESULT();
}
