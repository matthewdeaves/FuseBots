/*
 * tilemap.h -- The three compiled-in maps and the live tile grid.
 *
 * The grid lives in gC->map; these calls read and write it.
 */
#ifndef TILEMAP_H
#define TILEMAP_H

#include "coredefs.h"

void TileMap_Init(void);              /* load map 0 (startup) */
void TileMap_Load(int mapId);
short TileMap_GetCols(void);
short TileMap_GetRows(void);
short TileMap_GetSpawnCol(short idx);
short TileMap_GetSpawnRow(short idx);
TileMap *TileMap_Get(void);

int  Map_HasBlock(int mapId, int col, int row);  /* block at round start */
/* A row of the map's text, for a look at all of it. */
const char *Map_Row(int mapId, int row);
#define MAP_CRATE '+'
unsigned short Map_Crc(int mapId);
const char *Map_Name(int mapId);
int  Map_Theme(int mapId);
/* Sudden death's i-th wall, in a spiral.  from: which corner it starts in
 * (1: on the right, + 2: at the bottom), + 4 to go round the other way. */
#define CLOSE_WAYS 8
void Map_CloseCell(int from, int i, int *col, int *row);
int  Map_CloseCount(void);
int  Map_CloseField(void);  /* walls until only the middle field is left */

#endif /* TILEMAP_H */
