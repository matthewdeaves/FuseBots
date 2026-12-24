/*
 * tilemap.c -- The three maps (compiled in, identical on every machine) and
 * the live tile grid.
 *
 * '#' wall, '+' place for a crate, '.' floor, 'S' spawn (slot order: the four
 * corners).  Which places hold one is drawn from the round's seed, each map by
 * a rule of its own, a quarter of it that the other three mirror: so no two
 * rounds are alike and no corner is better than another.
 */
#include "tilemap.h"
#include "core.h"
#include <string.h>

typedef struct {
    const char *name;
    const char *rows[MAP_ROWS];
} MapDef;

static const MapDef kMaps[MAP_COUNT] = {
    { "Garden", {
        "###############",
        "#S..+++++++..S#",
        "#.#+#+#+#+#+#.#",
        "#.+++++++++++.#",
        "#+#+#+#+#+#+#+#",
        "#+++++...+++++#",
        "#+#+#.#.#.#+#+#",
        "#+++++...+++++#",
        "#+#+#+#+#+#+#+#",
        "#.+++++++++++.#",
        "#.#+#+#+#+#+#.#",
        "#S..+++++++..S#",
        "###############" } },
    { "Factory", {
        "###############",
        "#S..++#+#++..S#",
        "#.##++#+#++##.#",
        "#.++++...++++.#",
        "#++##+###+##++#",
        "#+++++...+++++#",
        "###+#+#.#+#+###",
        "#+++++...+++++#",
        "#++##+###+##++#",
        "#.++++...++++.#",
        "#.##++#+#++##.#",
        "#S..++#+#++..S#",
        "###############" } },
    { "Ice", {
        "###############",
        "#S..+++.+++..S#",
        "#.#+++#+#+++#.#",
        "#.++#+++++#++.#",
        "#++++++#++++++#",
        "#+#++#...#++#+#",
        "#...+..#..+...#",
        "#+#++#...#++#+#",
        "#++++++#++++++#",
        "#.++#+++++#++.#",
        "#.#+++#+#+++#.#",
        "#S..+++.+++..S#",
        "###############" } }
};

/* Slot order: top left, bottom right, top right, bottom left, so that two
 * players start as far apart as possible. */
static const short kSpawnCol[MAX_PLAYERS] = { 1, MAP_COLS - 2, MAP_COLS - 2, 1 };
static const short kSpawnRow[MAX_PLAYERS] = { 1, MAP_ROWS - 2, 1, MAP_ROWS - 2 };

/* Out of 16, how likely a place holds a crate.  draw: the round's own number.
 * Column 7 and row 6 are the middle ones. */
static int Garden(int c, int r, int draw)
{
    /* a clearing in the middle, now small, now wide */
    return MAP_COLS / 2 - c + MAP_ROWS / 2 - r <= 1 + draw % 3 ? 0 : 13;
}

static int Factory(int c, int r, int draw)
{
    /* full, but for two of its three long halls */
    int hall = r == 3 ? 0 : r == 5 ? 1 : c == 5 ? 2 : draw % 3;

    return hall == draw % 3 ? 15 : 3;
}

static int Ice(int c, int r, int draw)
{
    /* islands of crates, three wide and two high, in open ice: eight of the
     * twelve there is room for, in 48 ways */
    static const unsigned char kStride[4] = { 1, 5, 7, 11 };
    int lump = (c + 1) / 3 + 3 * (r / 2);

    return (lump * kStride[draw & 3] + (draw >> 2) % 12) % 12 < 8 ? 16 : 4;
}

static int Next(unsigned long *h)
{
    *h = (*h * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
    return (int)(*h >> 16);
}

static int HoldsCrate(int mapId, int c, int r, int draw, int roll)
{
    int chance = mapId == 1 ? Factory(c, r, draw) :
                 mapId == 2 ? Ice(c, r, draw) : Garden(c, r, draw);

    return kMaps[mapId].rows[r][c] == MAP_CRATE &&
           (roll & 15) < chance;
}

/* Seed 0, which no round has, puts one in every place. */
static void LayCrates(int mapId, unsigned long seed)
{
    unsigned long h = seed;
    int c, r, draw;

    memset(gC->laid, 0, sizeof(gC->laid));
    draw = seed ? Next(&h) : 0;
    for (r = 1; r <= MAP_ROWS / 2; r++) {
        TileBits row = 0;

        for (c = 1; c <= MAP_COLS / 2; c++) {
            if (seed ? !HoldsCrate(mapId, c, r, draw, Next(&h))
                     : kMaps[mapId].rows[r][c] != MAP_CRATE)
                continue;
            row |= (TileBits)(1 << c | 1 << (MAP_COLS - 1 - c));
        }
        gC->laid[r] = gC->laid[MAP_ROWS - 1 - r] = row;
    }
}

void TileMap_Load(int mapId, unsigned long seed)
{
    TileMap *m = &gC->map;
    short c, r;

    if (mapId < 0 || mapId >= MAP_COUNT) mapId = 0;
    LayCrates(mapId, seed);
    m->cols = MAP_COLS;
    m->rows = MAP_ROWS;
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            m->tiles[r][c] = (unsigned char)
                (kMaps[mapId].rows[r][c] == '#' ? TILE_WALL :
                 Map_HasBlock(c, r) ? TILE_BLOCK : TILE_FLOOR);
        }
    }
    gC->tileSeq++;
}

void TileMap_Init(void)
{
    TileMap_Load(0, 0);
}

TileMap *TileMap_Get(void)
{
    return &gC->map;
}

short TileMap_GetCols(void) { return MAP_COLS; }
short TileMap_GetRows(void) { return MAP_ROWS; }

short TileMap_GetSpawnCol(short idx)
{
    return kSpawnCol[idx & (MAX_PLAYERS - 1)];
}

short TileMap_GetSpawnRow(short idx)
{
    return kSpawnRow[idx & (MAX_PLAYERS - 1)];
}

int Map_HasBlock(int col, int row)
{
    if (col < 0 || col >= MAP_COLS || row < 0 || row >= MAP_ROWS) return 0;
    return gC->laid[row] >> col & 1;
}

const char *Map_Row(int mapId, int row)
{
    return kMaps[(mapId >= 0 && mapId < MAP_COUNT) ? mapId : 0].rows[row];
}

/* CRC-16/CCITT of the map text: machines must hold the same data. */
unsigned short Map_Crc(int mapId)
{
    unsigned short crc = 0xFFFF;
    short r, c, b;

    if (mapId < 0 || mapId >= MAP_COUNT) return 0;
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            crc ^= (unsigned short)((unsigned char)kMaps[mapId].rows[r][c] << 8);
            for (b = 0; b < 8; b++) {
                crc = (unsigned short)((crc & 0x8000) ? (crc << 1) ^ 0x1021
                                                      : crc << 1);
            }
        }
    }
    return crc;
}

const char *Map_Name(int mapId)
{
    if (mapId == MAP_ALL) return "All in turn";
    return kMaps[(mapId >= 0 && mapId < MAP_COUNT) ? mapId : 0].name;
}

int Map_Theme(int mapId)
{
    return (mapId >= 0 && mapId < MAP_COUNT) ? mapId : 0;
}

int Map_CloseCount(void)
{
    return (MAP_COLS - 2) * (MAP_ROWS - 2);
}

/* The middle field: what the outer CLOSE_RINGS rings leave. */
#define CLOSE_RINGS 3

int Map_CloseField(void)
{
    return Map_CloseCount() - (MAP_COLS - 2 - 2 * CLOSE_RINGS) *
                              (MAP_ROWS - 2 - 2 * CLOSE_RINGS);
}

/* The i-th cell of a ring w by h, clockwise from its top left. */
static void RingCell(int i, int w, int h, int *x, int *y)
{
    if (i < w) {
        *x = i;
        *y = 0;
    } else if (i < w + h - 1) {
        *x = w - 1;
        *y = i - w + 1;
    } else if (i < 2 * w + h - 2) {
        *x = 2 * w + h - 3 - i;
        *y = h - 1;
    } else {
        *x = 0;
        *y = 2 * (w + h) - 4 - i;
    }
}

void Map_CloseCell(int from, int i, int *col, int *row)
{
    int edge = 1, w = MAP_COLS - 2, h = MAP_ROWS - 2, x, y;

    *col = MAP_COLS / 2;
    *row = MAP_ROWS / 2;
    if (i >= Map_CloseCount()) return;
    while (h > 1 && i >= 2 * (w + h) - 4) {
        i -= 2 * (w + h) - 4;
        edge++;
        w -= 2;
        h -= 2;
    }
    if ((from & 4) && h > 1 && i > 0) i = 2 * (w + h) - 4 - i;
    RingCell(i, w, h, &x, &y);
    if (from & 1) x = w - 1 - x;
    if (from & 2) y = h - 1 - y;
    *col = edge + x;
    *row = edge + y;
}
