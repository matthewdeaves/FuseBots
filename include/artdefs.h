/*
 * artdefs.h -- Sprite sheet layout shared by the art pipeline and renderers.
 *
 * Every sheet is a grid of equal cells. T is the tier's tile size: 64 (SDL),
 * 32 (colour classic), 16 (Mac SE). The same column/row numbers are valid on
 * every tier. tools/art/ must emit exactly this layout.
 * Pure constants: no Toolbox, usable from host tests.
 */
#ifndef ARTDEFS_H
#define ARTDEFS_H

/* tiles: one row per theme, cells T x T, opaque */
#define ART_THEMES          3   /* 0 garden, 1 factory, 2 ice */
#define ART_TILE_FLOOR_A    0
#define ART_TILE_FLOOR_B    1
#define ART_TILE_FLOOR_SHADE 2  /* floor directly below a wall or block */
#define ART_TILE_BORDER     3   /* outer wall */
#define ART_TILE_PILLAR     4   /* inner wall */
#define ART_TILE_BLOCK      5
#define ART_TILE_CRUMBLE    6   /* 6..9: block breaking up, drawn over floor */
#define ART_CRUMBLE_FRAMES  4
#define ART_TILE_COLS       10

/* players: one row per colour, cells T wide x 3T/2 tall, feet on the cell
 * bottom; the top T/2 overlaps the tile above. Masked. */
#define ART_COLOURS         4   /* 0 white, 1 red, 2 blue, 3 yellow */
#define ART_WALK_FRAMES     3   /* 0 stand, 1 left step, 2 right step */
#define ART_POSE_WALK(dir, frame) (((dir) - 1) * ART_WALK_FRAMES + (frame))
                                /* dir: DIR_UP..DIR_RIGHT, columns 0..11 */
#define ART_POSE_DEATH      12  /* 12..17 */
#define ART_DEATH_FRAMES    6
#define ART_POSE_WIN        18  /* 18..19 */
#define ART_WIN_FRAMES      2
#define ART_POSES           20

/* bombs: one row, cells T x T, masked */
#define ART_BOMB_FRAMES     4

/* flame: columns are pieces, rows are frames, cells T x T, masked */
#define ART_FLAME_CENTRE    0
#define ART_FLAME_H         1
#define ART_FLAME_V         2
#define ART_FLAME_END_U     3
#define ART_FLAME_END_D     4
#define ART_FLAME_END_L     5
#define ART_FLAME_END_R     6
#define ART_FLAME_PIECES    7
#define ART_FLAME_FRAMES    4

/* powerups: columns are types, rows are frames, cells T x T, masked */
#define ART_POWER_FLAME     0
#define ART_POWER_BOMB      1
#define ART_POWER_SPEED     2
#define ART_POWER_TYPES     3
#define ART_POWER_FRAMES    2

/* icons: one row, cells T x T, masked. 0..3 player portraits by colour */
#define ART_ICON_TROPHY     4
#define ART_ICON_BOT        5
#define ART_ICON_READY      6
#define ART_ICON_NET        7
#define ART_ICONS           8

/* full-window pictures */
#define ART_PIC_TITLE       0
#define ART_PIC_BACKDROP    1   /* quiet background for lobby and scores */
#define ART_PICS            2

/* The window is the 15 x 13 tile field plus a panel to its right. */
#define ART_PANEL_TILES     5   /* window is 20 x 13 tiles */

#endif /* ARTDEFS_H */
