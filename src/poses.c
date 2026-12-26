/*
 * poses.c -- Which picture shows a player pose or a place of the map, for
 * both renderers.
 */
#include "renderer.h"
#include "artdefs.h"
#include "coredefs.h"

static int Solid(const TileMap *map, short c, short r)
{
    return map->tiles[r][c] == TILE_WALL || map->tiles[r][c] == TILE_BLOCK;
}

/* Floor under something solid: its shadow goes on over a side only where the
 * next cell is floor in the shade too, or it would end there in a hard edge. */
static short Shade(const TileMap *map, short c, short r)
{
    static const unsigned char kEnds[4] = {
        ART_TILE_FLOOR_SHADE, ART_TILE_SHADE_L,
        ART_TILE_SHADE_R, ART_TILE_SHADE_LR
    };
    short ends = 0;

    if (Solid(map, (short)(c - 1), r)
        || !Solid(map, (short)(c - 1), (short)(r - 1))) ends = 1;
    if (Solid(map, (short)(c + 1), r)
        || !Solid(map, (short)(c + 1), (short)(r - 1))) ends |= 2;
    return kEnds[ends];
}

/* Floors by a number out of the place, so that no row or square of them shows:
 * three quiet ones, and FLOOR_B now and then. */
static short Floor(const TileMap *map, short c, short r, int plain)
{
    static const unsigned char kFloors[8] = {
        ART_TILE_FLOOR_A, ART_TILE_FLOOR_C, ART_TILE_FLOOR_D, ART_TILE_FLOOR_A,
        ART_TILE_FLOOR_B, ART_TILE_FLOOR_C, ART_TILE_FLOOR_A, ART_TILE_FLOOR_D
    };
    unsigned short mix;

    if (r > 0 && Solid(map, c, (short)(r - 1)))
        return plain ? ART_TILE_FLOOR_SHADE : Shade(map, c, r);
    mix = (unsigned short)(((unsigned)(c * 51) ^ (unsigned)(r * 54)) * 3841U);
    return kFloors[(mix >> 9) & 7];
}

/* The ring round the field, a picture for each side and corner; more: another
 * of the same kind. */
static short Border(short c, short r, short cols, short rows, int more)
{
    int right = c == cols - 1, end = right || c == 0;

    if (r == 0 && !end)
        return (short)(more ? ART_TILE_BORDER_B : ART_TILE_BORDER);
    if (r == 0) return (short)(ART_TILE_CORNER_TL + right);
    if (r == rows - 1)
        return (short)(end ? ART_TILE_CORNER_BL + right
                           : ART_TILE_BOTTOM + more);
    return (short)(ART_TILE_SIDE_L + right + 2 * more);
}

/* Walls by where they stand, and more than one of a kind by the place alone.
 * The outer ring is wall, so floor always has a neighbour each side.  TOP_B:
 * the columns of BORDER_B, which Anim_Life knows too. */
#define TOP_B ((1 << 1) | (1 << 4) | (1 << 6) | (1 << 10) | (1 << 12))

short Renderer_TileColumn(const TileMap *map, short c, short r,
                          short cols, short rows, int plain)
{
    static const unsigned char kBlocks[5] = {
        ART_TILE_BLOCK, ART_TILE_BLOCK_B, ART_TILE_BLOCK,
        ART_TILE_BLOCK_C, ART_TILE_BLOCK_B
    };
    unsigned char tile = map->tiles[r][c];
    short pick;

    if (tile != TILE_WALL && tile != TILE_BLOCK) return Floor(map, c, r, plain);
    pick = (short)MOD16(r * (c + 2), 5);
    if (tile == TILE_WALL) {
        if (r == 0 || c == 0 || r == rows - 1 || c == cols - 1)
            return Border(c, r, cols, rows, r ? pick == 2 : (TOP_B >> c) & 1);
        return (short)(pick == 1 || pick == 3 ? ART_TILE_PILLAR_B
                                              : ART_TILE_PILLAR);
    }
    return kBlocks[pick];
}

short Renderer_BigColumn(short pose)
{
    /* the dance has six poses, the big jump four */
    static const unsigned char kJump[ART_WIN_FRAMES] = { 0, 1, 2, 2, 3, 0 };
    /* breathe, blink, and the two looks round, which are not seen face on */
    static const unsigned char kIdle[ART_IDLE_FRAMES] = { 2, 1, 0, 0 };

    if (pose >= ART_CARD_LOSE && pose < ART_CARD_LOSE + ART_BIG_LOSE_FRAMES)
        return (short)(ART_BIG_LOSE + pose - ART_CARD_LOSE);
    if (pose >= ART_POSE_IDLE && pose < ART_POSE_IDLE + ART_IDLE_FRAMES)
        return (short)(ART_BIG_IDLE + kIdle[pose - ART_POSE_IDLE]);
    if (pose >= ART_POSE_WIN && pose < ART_POSE_WIN + ART_WIN_FRAMES)
        return (short)(ART_BIG_WIN + kJump[pose - ART_POSE_WIN]);
    return (short)(pose == ART_POSE_STAND(DIR_DOWN) ? ART_BIG_IDLE : -1);
}

short Renderer_SmallPose(short pose)
{
    /* a mood without its art: breathing, or just standing */
    if (pose >= ART_POSE_MOOD)
        return (short)(pose - ART_POSE_MOOD < ART_MOOD_WORRY
                       ? ART_POSE_IDLE + (pose - ART_POSE_MOOD) % ART_IDLE_FRAMES
                       : ART_POSE_STAND(DIR_DOWN));
    return (short)(pose >= ART_CARD_LOSE ? ART_POSE_DEATH + 1 : pose);
}
