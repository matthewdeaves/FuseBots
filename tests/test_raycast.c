/*
 * test_raycast.c -- Host unit tests for blast reach (raycast.c): floor is
 * covered, a wall stops the ray short, a crate is covered and stops it unless
 * the bomb pierces.
 */
#include "raycast.h"
#include "test_util.h"
#include <string.h>

#define RIGHT 1
#define LEFT  (-1)
#define DOWN  MAX_GRID_COLS
#define UP    (-MAX_GRID_COLS)

static unsigned char gTiles[MAX_GRID_ROWS * MAX_GRID_COLS];

static void reset(void)
{
    memset(gTiles, TILE_FLOOR, sizeof(gTiles));
}

static void setTile(short col, short row, unsigned char v)
{
    gTiles[row * MAX_GRID_COLS + col] = v;
}

/* From a bomb at (7,6). */
static short reach(int step, short range, int pierce)
{
    return Ray_Reach(gTiles + 6 * MAX_GRID_COLS + 7, (short)step, range,
                     pierce);
}

static void test_open_floor(void)
{
    printf("test_open_floor\n");
    reset();
    CHECK_EQ(reach(RIGHT, 2, 0), 2, "right reaches full range");
    CHECK_EQ(reach(LEFT, 2, 0), 2, "left reaches full range");
    CHECK_EQ(reach(UP, 2, 0), 2, "up reaches full range");
    CHECK_EQ(reach(DOWN, 2, 0), 2, "down reaches full range");
    CHECK_EQ(reach(RIGHT, 0, 0), 0, "zero range covers nothing");
}

static void test_wall_stops_short(void)
{
    int pierce;

    printf("test_wall_stops_short\n");
    for (pierce = 0; pierce < 2; pierce++) {
        reset();
        setTile(9, 6, TILE_WALL);
        CHECK_EQ(reach(RIGHT, 3, pierce), 1, "wall at dist 2 -> reach 1");
        setTile(8, 6, TILE_WALL);
        CHECK_EQ(reach(RIGHT, 3, pierce), 0, "wall at dist 1 -> reach 0");
        setTile(7, 4, TILE_WALL);
        CHECK_EQ(reach(UP, 5, pierce), 1, "and going up");
    }
}

static void test_crate_stops(void)
{
    printf("test_crate_stops\n");
    reset();
    setTile(9, 6, TILE_BLOCK);
    CHECK_EQ(reach(RIGHT, 3, 0), 2, "crate at dist 2 -> reach 2");
    CHECK_EQ(reach(RIGHT, 1, 0), 1, "crate out of range");
    setTile(8, 6, TILE_BLOCK);
    CHECK_EQ(reach(RIGHT, 3, 0), 1, "crate at dist 1 -> reach 1");
    setTile(7, 8, TILE_BLOCK);
    CHECK_EQ(reach(DOWN, 5, 0), 2, "and going down");
}

static void test_pierce(void)
{
    printf("test_pierce\n");
    reset();
    setTile(8, 6, TILE_BLOCK);
    setTile(9, 6, TILE_BLOCK);
    CHECK_EQ(reach(RIGHT, 4, 1), 4, "through both crates");
    setTile(10, 6, TILE_WALL);
    CHECK_EQ(reach(RIGHT, 4, 1), 2, "up to the wall behind them");
}

static void test_crate_behind_wall(void)
{
    printf("test_crate_behind_wall\n");
    reset();
    setTile(8, 6, TILE_WALL);
    setTile(9, 6, TILE_BLOCK);
    CHECK_EQ(reach(RIGHT, 3, 0), 0, "wall shadows the crate behind it");
}

int main(void)
{
    printf("== test_raycast ==\n");
    test_open_floor();
    test_wall_stops_short();
    test_crate_stops();
    test_pierce();
    test_crate_behind_wall();
    return TEST_RESULT();
}
