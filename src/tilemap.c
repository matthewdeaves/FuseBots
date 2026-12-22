/*
 * tilemap.c -- The three maps (compiled in, identical on every machine) and
 * the live tile grid.
 *
 * '#' wall, '+' block, '.' floor, 'S' spawn (slot order: the four corners).
 */
#include "tilemap.h"
#include "core.h"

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

void TileMap_Load(int mapId)
{
    TileMap *m = &gC->map;
    short c, r;
    char ch;

    if (mapId < 0 || mapId >= MAP_COUNT) mapId = 0;
    m->cols = MAP_COLS;
    m->rows = MAP_ROWS;
    for (r = 0; r < MAP_ROWS; r++) {
        for (c = 0; c < MAP_COLS; c++) {
            ch = kMaps[mapId].rows[r][c];
            m->tiles[r][c] = (unsigned char)(ch == '#' ? TILE_WALL :
                                             ch == '+' ? TILE_BLOCK :
                                                         TILE_FLOOR);
        }
    }
    for (c = 0; c < MAX_PLAYERS; c++) {
        m->spawnCols[c] = kSpawnCol[c];
        m->spawnRows[c] = kSpawnRow[c];
    }
    m->spawnCount = MAX_PLAYERS;
}

void TileMap_Init(void)
{
    TileMap_Load(0);
}

TileMap *TileMap_Get(void)
{
    return &gC->map;
}

short TileMap_GetCols(void) { return MAP_COLS; }
short TileMap_GetRows(void) { return MAP_ROWS; }

unsigned char TileMap_GetTile(short col, short row)
{
    if (col < 0 || col >= MAP_COLS || row < 0 || row >= MAP_ROWS)
        return TILE_WALL;
    return gC->map.tiles[row][col];
}

void TileMap_SetTile(short col, short row, unsigned char type)
{
    if (col < 0 || col >= MAP_COLS || row < 0 || row >= MAP_ROWS) return;
    gC->map.tiles[row][col] = type;
}

short TileMap_GetSpawnCol(short idx)
{
    return kSpawnCol[idx & (MAX_PLAYERS - 1)];
}

short TileMap_GetSpawnRow(short idx)
{
    return kSpawnRow[idx & (MAX_PLAYERS - 1)];
}

int Map_HasBlock(int mapId, int col, int row)
{
    if (mapId < 0 || mapId >= MAP_COUNT || col < 0 || col >= MAP_COLS ||
        row < 0 || row >= MAP_ROWS) return 0;
    return kMaps[mapId].rows[row][col] == '+';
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
    return kMaps[(mapId >= 0 && mapId < MAP_COUNT) ? mapId : 0].name;
}

int Map_Theme(int mapId)
{
    return (mapId >= 0 && mapId < MAP_COUNT) ? mapId : 0;
}

/* Interior cells in a clockwise spiral from the top left. */
int Map_CloseCount(void)
{
    return (MAP_COLS - 2) * (MAP_ROWS - 2);
}

void Map_CloseCell(int i, int *col, int *row)
{
    int x0 = 1, y0 = 1, w = MAP_COLS - 2, h = MAP_ROWS - 2;
    int ring;

    while (w > 0 && h > 0) {
        ring = (w == 1) ? h : (h == 1) ? w : 2 * (w + h) - 4;
        if (i < ring) break;
        i -= ring;
        x0++;
        y0++;
        w -= 2;
        h -= 2;
    }
    if (w <= 0 || h <= 0) {
        *col = MAP_COLS / 2;
        *row = MAP_ROWS / 2;
    } else if (i < w) {
        *col = x0 + i;
        *row = y0;
    } else if (i < w + h - 1) {
        *col = x0 + w - 1;
        *row = y0 + (i - w + 1);
    } else if (i < 2 * w + h - 2) {
        *col = x0 + w - 1 - (i - (w + h - 2));
        *row = y0 + h - 1;
    } else {
        *col = x0;
        *row = y0 + h - 1 - (i - (2 * w + h - 3));
    }
}
