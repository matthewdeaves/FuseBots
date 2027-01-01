/*
 * artdefs.h -- Sprite sheet layout shared by the art pipeline and renderers.
 *
 * Every sheet is a grid of equal cells. T is the tier's tile size: 64 (SDL),
 * 32 (colour classic), 24 (Mac SE). The same column/row numbers are valid on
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
#define ART_TILE_BORDER     3   /* outer wall, along the top */
#define ART_TILE_PILLAR     4   /* inner wall */
#define ART_TILE_BLOCK      5
#define ART_TILE_CRUMBLE    6   /* 6..11: block breaking up, drawn over floor */
#define ART_CRUMBLE_FRAMES  6
#define ART_TILE_FALLING    12  /* the next wall comes down here */
/* The same shaded floor where the shade ends: to the left, to the right, or
 * both, the next tile is floor without shade. */
#define ART_TILE_SHADE_L    13
#define ART_TILE_SHADE_R    14
#define ART_TILE_SHADE_LR   15
/* More of a kind, to be picked from the place alone, so that every machine
 * shows the same map. A block breaks up into the same pieces. The Mac SE has
 * one pillar and two blocks: there PILLAR_B and BLOCK_C repeat the first. */
#define ART_TILE_BORDER_B   16
#define ART_TILE_PILLAR_B   17
#define ART_TILE_BLOCK_B    18
#define ART_TILE_BLOCK_C    19
/* The outer wall down the sides (L: at the window's left), its corners (top
 * left, top right, bottom left, bottom right) and along the bottom. A side's
 * cell goes on in the next one above and below, a corner in both its
 * neighbours. _B is a second of its kind, for about every fifth. BORDER and
 * BORDER_B, at five places of its own (Renderer_TileColumn), are the top's
 * alone; only BORDER_B stirs (life) and only BORDER has flowers (below). */
#define ART_TILE_SIDE_L     20
#define ART_TILE_SIDE_R     21
#define ART_TILE_SIDE_L_B   22
#define ART_TILE_SIDE_R_B   23
#define ART_TILE_CORNER_TL  24
#define ART_TILE_CORNER_TR  25
#define ART_TILE_CORNER_BL  26
#define ART_TILE_CORNER_BR  27
#define ART_TILE_BOTTOM     28
#define ART_TILE_BOTTOM_B   29
/* Two more floors, as quiet as FLOOR_A; FLOOR_B has the flowers, the tread or
 * the bubbles and is the rare one. */
#define ART_TILE_FLOOR_C    30
#define ART_TILE_FLOOR_D    31
/* 2048 pixels wide at 64: no column more, there old graphics cards end */
#define ART_TILE_COLS       32

/* A set at 128 pixels a cell for SDL (resources/gfx/sdl128): tiles0.bmp to tiles2.bmp a map each,
 * players0.bmp to players3.bmp a robot each. The columns above and the poses
 * below run on from row to row, so many in a row: nothing is over 2048. */
#define ART_128_TILES_ACROSS 15
#define ART_128_POSES_ACROSS 13

/* The garden's hedge is one tile with two flowers, which all round the field
 * read as ruled dots.  So each border tile keeps both, one or neither, chosen
 * from its place alone (every machine shows the same garden): a flower is
 * covered with the leaves ART_HEDGE_COVER below it.  Rects are left, top,
 * right, bottom in 64ths of a tile.  The other themes, and the Mac SE's
 * patterned hedge, have no flowers. */
#define ART_HEDGE_FLOWERS   2
#define ART_HEDGE_RECTS     { { 12, 12, 24, 24 }, { 44, 4, 56, 14 } }
#define ART_HEDGE_COVER     18
/* bit n set: flower n is covered */
#define ART_HEDGE_PICK(c, r) \
    ((((c) * (c) * 5 + (c) * 3 + (r) * (r) * 7 + (r) * 11) >> 1) & 3)

/* life: what stirs on BORDER_B, one row per theme, cells T x T, masked: only
 * the dots that differ from the tile. The tile alone is the first picture, then
 * the tile with cell 0, 1 and 2 over it, round and round. Garden: the flowers
 * nod; factory: the valve turns, steam; ice: a glint. Colour PICT 314, Mac SE
 * PICT 505 and mask 515, sdl/life.bmp. */
#define ART_LIFE_FRAMES     3

/* players: cells T wide x 3T/2 tall, feet on the cell bottom; the top T/2
 * overlaps the tile above. Masked. The poses of one colour fill ART_POSE_ROWS
 * rows of ART_POSE_COLS, so the 64 px sheet stays under 2048 px wide, the
 * texture limit of early OS X graphics cards. */
#define ART_COLOURS         4   /* 0 white, 1 red, 2 blue, 3 yellow */
#define ART_WALK_FRAMES     6   /* one full cycle: two steps */
#define ART_POSE_STAND(dir) (((dir) - 1) * (ART_WALK_FRAMES + 1))
#define ART_POSE_WALK(dir, frame) (ART_POSE_STAND(dir) + 1 + (frame))
                                /* dir: DIR_UP..DIR_RIGHT, poses 0..27 */
#define ART_POSE_IDLE       28  /* 28..31: standing a while, facing down */
#define ART_IDLE_FRAMES     4
#define ART_POSE_DEATH      32  /* 32..39 */
#define ART_DEATH_FRAMES    8
#define ART_POSE_WIN        40  /* 40..45: a dance that loops */
#define ART_WIN_FRAMES      6
#define ART_POSE_SPAWN      46  /* 46..49: popping in at the round start */
#define ART_SPAWN_FRAMES    4
#define ART_POSES           50
#define ART_POSE_COLS       25
#define ART_POSE_ROWS       2
#define ART_PLAYER_COL(pose)         ((pose) % ART_POSE_COLS)
#define ART_PLAYER_ROW(colour, pose) \
    ((colour) * ART_POSE_ROWS + (pose) / ART_POSE_COLS)

/* bombs: one row, cells T x T, masked */
#define ART_BOMB_TICK       0   /* 0..5: looping pulse with a moving spark */
#define ART_BOMB_TICK_FRAMES 6
#define ART_BOMB_HOT        6   /* 6..7: about to explode, swapped quickly */
#define ART_BOMB_HOT_FRAMES 2
#define ART_BOMB_FRAMES     8

/* flame: columns are pieces, rows are frames, cells T x T, masked.
 * 0..1 burst out, 2..5 burn (loop), 6 dying; the Mac SE keeps 1..2 only
 * and is not shown, since a flame kills to its last tick. The flame fills the
 * deadly tile for as long as it kills. */
/* The pieces, in the order of the rules' flame shapes (core.h): a shape is
 * drawn as the piece of the same number. */
#define ART_FLAME_CENTRE    0
#define ART_FLAME_H         1
#define ART_FLAME_V         2
#define ART_FLAME_END_U     3
#define ART_FLAME_END_D     4
#define ART_FLAME_END_L     5
#define ART_FLAME_END_R     6
#define ART_FLAME_PIECES    7
#define ART_FLAME_BURN      2
#define ART_FLAME_BURN_FRAMES 4
#define ART_FLAME_DIE       6
#define ART_FLAME_FRAMES    7
/* the Mac SE draws the burst and the fire only (anim.c), and its sheet holds
   just those two rows, from this frame on */
#define ART_SE_FLAME_FIRST  1
#define ART_SE_FLAME_ROWS   2

/* powerups: columns are types, rows are frames (bob and glint, a loop),
 * cells T x T, masked */
#define ART_POWER_FLAME     0
#define ART_POWER_BOMB      1
#define ART_POWER_SPEED     2
#define ART_POWER_SHIELD    3
#define ART_POWER_PIERCE    4
#define ART_POWER_KICK      5
#define ART_POWER_TYPES     6
#define ART_POWER_FRAMES    6

/* shield: one row of cells T wide x 3T/2 tall, like a player's, masked and
   drawn over the player who has one */
#define ART_SHIELD_LOOP          0  /* a bubble with a moving glint */
#define ART_SHIELD_LOOP_FRAMES   6
#define ART_SHIELD_BREAK         6  /* it cracks, then shards fly out */
#define ART_SHIELD_BREAK_FRAMES  5
#define ART_SHIELD_FRAMES       11

/* ---- Moods: a robot left standing, and one beside a lit bomb ----
 * One row a colour, cells T wide x 3T/2 tall like a player's, masked, seen from
 * the front: colour PICT 312 and sdl/moods.bmp; the Mac SE has none.
 * The fidget is each robot's own and is played once through; the two worried
 * columns look to the left and to the right, a loop for a bomb on any side. */
#define ART_MOOD_FIDGET         0
#define ART_MOOD_FIDGET_FRAMES  4
#define ART_MOOD_WORRY          4
#define ART_MOOD_WORRY_FRAMES   2
#define ART_MOOD_COLS           6
/* as a pose, + ART_MOOD_*: beyond every other */
#define ART_POSE_MOOD           64

/* ---- Marks: drawn over a bomb and on the floor, one row a colour ----
 * Cells T x T, masked: colour PICT 311, Mac SE PICT 502 and mask 512,
 * sdl/marks.bmp. The colour matters for the bombs' rivets and for the one who
 * is out; the other marks are the same in every row. A piercing bomb has an
 * arrow through it. The scorch and the crate to come lie on any floor. */
#define ART_MARK_SIZES      3       /* reach 1 and 2, 3 and 4, 5 and more */
#define ART_MARK_SCORCH     (ART_MARK_SIZES * 2)    /* after the piercing 3 */
#define ART_MARK_PUFF       (ART_MARK_SCORCH + 1)
#define ART_MARK_SPARK      (ART_MARK_PUFF + 1)     /* one who is out */
#define ART_MARK_COMING     (ART_MARK_PUFF + 2)     /* a crate is about to */
#define ART_MARK_COLS       (ART_MARK_COMING + 1)

/* fx: columns are frames, cells T x T, masked. Played once,
 * for show only: an effect never looks like flame and never hides a bomb. */
#define ART_FX_DUST         0   /* feet, and a bomb being put down */
#define ART_FX_PICKUP       1   /* sparkle when a power-up is taken */
#define ART_FX_SMOKE        2   /* where flame was */
#define ART_FX_CHIPS        3   /* pieces of a broken block */
#define ART_FX_KINDS        4
#define ART_FX_FRAMES       6
/* The sheet's rows: dust, sparkle, then smoke and chips once per theme. The
   Mac SE draws neither dust nor smoke: sparkle, then chips per theme. */
#define ART_FX_ROW_SMOKE    2
#define ART_FX_ROW_CHIPS    5
#define ART_FX_ROWS         8
#define ART_SE_FX_ROW_CHIPS 1
#define ART_SE_FX_ROWS      4

/* icons: one row, cells T x T, masked. 0..3 player portraits by colour */
#define ART_ICON_TROPHY     4
#define ART_ICON_BOT        5
#define ART_ICON_READY      6
#define ART_ICONS           7

/* big bombers for the lobby and score screens: one row a colour, seen face
 * on at their own height (the podium), masked. Columns ART_BIG_IDLE + 0..2
 * (rest, blink, breathe), ART_BIG_WIN + 0..3 (the winner's jump: crouch,
 * rise, hang, land) and ART_BIG_LOSE + 0..3 (slump, sigh, hands apart,
 * clap). A cell is (s x T) wide and (s x 3T / 2) high: s = 3 on SDL
 * (192 x 288), 2 on colour classic (64 x 96) and on the Mac SE (48 x 72).
 * The feet are at the very bottom. Colour PICT 310, Mac SE PICT 419 and mask
 * 418, sdl/bigbots.bmp. */
#define ART_BIG_IDLE        0
#define ART_BIG_IDLE_FRAMES 3
#define ART_BIG_WIN         3
#define ART_BIG_WIN_FRAMES  4
#define ART_BIG_LOSE        7
#define ART_BIG_LOSE_FRAMES 4
#define ART_BIG_COLS        11
#define ART_BIG_SCALE_SDL   3
#define ART_BIG_SCALE_CLASSIC 2

/* The loser's poses on the card, which only the big art has: slump, sigh,
 * hands apart, clap. Renderer_DrawActorBig takes them beside ART_POSE_*. */
#define ART_CARD_LOSE       ART_POSES

/* full-window pictures */
#define ART_PIC_TITLE       0
#define ART_PIC_BACKDROP    1   /* quiet background for lobby and scores */
#define ART_PICS            2

/* The part of the title picture left calm for the menu, in window pixels of
 * each tier (SDL 1280x832, colour 640x416, Mac SE 512x312). The logo is part
 * of the picture, so nothing draws the title text over it. */
#define ART_TITLE_FREE_SDL_X     384
#define ART_TITLE_FREE_SDL_Y     352
#define ART_TITLE_FREE_SDL_W     512
#define ART_TITLE_FREE_SDL_H     480
#define ART_TITLE_FREE_COLOUR_X  192
#define ART_TITLE_FREE_COLOUR_Y  176
#define ART_TITLE_FREE_COLOUR_W  256
#define ART_TITLE_FREE_COLOUR_H  240
#define ART_TITLE_FREE_SE_X      152
#define ART_TITLE_FREE_SE_Y      132
#define ART_TITLE_FREE_SE_W      208
#define ART_TITLE_FREE_SE_H      180

/* The title's four robots shut their eyes: sheet titlelife, one row, a cell a
 * robot from left to right (Rusty, Pip, Bolt, Zig), copied plain to X, Y of the
 * window; drawing the same piece of the title opens them again. Colour PICT
 * 313, Mac SE PICT 504, sdl/titlelife.bmp. On the SE every cell begins at a
 * multiple of 16 dots, here and in the window: whole words. */
#define ART_TITLE_LIFE_COLOUR_W   48
#define ART_TITLE_LIFE_COLOUR_H   24
#define ART_TITLE_LIFE_COLOUR_X0  36
#define ART_TITLE_LIFE_COLOUR_Y0  261
#define ART_TITLE_LIFE_COLOUR_X1  121
#define ART_TITLE_LIFE_COLOUR_Y1  290
#define ART_TITLE_LIFE_COLOUR_X2  471
#define ART_TITLE_LIFE_COLOUR_Y2  291
#define ART_TITLE_LIFE_COLOUR_X3  551
#define ART_TITLE_LIFE_COLOUR_Y3  258
#define ART_TITLE_LIFE_SE_W   48
#define ART_TITLE_LIFE_SE_H   18
#define ART_TITLE_LIFE_SE_X0  16
#define ART_TITLE_LIFE_SE_Y0  210
#define ART_TITLE_LIFE_SE_X1  80
#define ART_TITLE_LIFE_SE_Y1  233
#define ART_TITLE_LIFE_SE_X2  368
#define ART_TITLE_LIFE_SE_Y2  230
#define ART_TITLE_LIFE_SE_X3  448
#define ART_TITLE_LIFE_SE_Y3  185
#define ART_TITLE_LIFE_SDL_W   96
#define ART_TITLE_LIFE_SDL_H   48
#define ART_TITLE_LIFE_SDL_X0  72
#define ART_TITLE_LIFE_SDL_Y0  522
#define ART_TITLE_LIFE_SDL_X1  242
#define ART_TITLE_LIFE_SDL_Y1  580
#define ART_TITLE_LIFE_SDL_X2  942
#define ART_TITLE_LIFE_SDL_Y2  582
#define ART_TITLE_LIFE_SDL_X3  1102
#define ART_TITLE_LIFE_SDL_Y3  516

/* SDL's title alone: a wind in the grass, and stars that twinkle. One sheet,
 * sdl/titlewind.bmp, copied plain to X, Y of the window; what lies there at rest
 * is the title itself. First two rows of tufts, a column a place: leaning to
 * the right, and further. Under them, from y = 2 * WIND_H, two rows of stars:
 * bright and dim. */
#define ART_TITLE_WIND_SDL_COUNT 6
#define ART_TITLE_WIND_SDL_W   64
#define ART_TITLE_WIND_SDL_H   48
#define ART_TITLE_WIND_SDL_X0  2
#define ART_TITLE_WIND_SDL_Y0  680
#define ART_TITLE_WIND_SDL_X1  98
#define ART_TITLE_WIND_SDL_Y1  680
#define ART_TITLE_WIND_SDL_X2  372
#define ART_TITLE_WIND_SDL_Y2  676
#define ART_TITLE_WIND_SDL_X3  880
#define ART_TITLE_WIND_SDL_Y3  682
#define ART_TITLE_WIND_SDL_X4  1104
#define ART_TITLE_WIND_SDL_Y4  690
#define ART_TITLE_WIND_SDL_X5  1152
#define ART_TITLE_WIND_SDL_Y5  636
#define ART_TITLE_STAR_SDL_COUNT 6
#define ART_TITLE_STAR_SDL_W   16
#define ART_TITLE_STAR_SDL_H   16
#define ART_TITLE_STAR_SDL_X0  168
#define ART_TITLE_STAR_SDL_Y0  4
#define ART_TITLE_STAR_SDL_X1  294
#define ART_TITLE_STAR_SDL_Y1  28
#define ART_TITLE_STAR_SDL_X2  547
#define ART_TITLE_STAR_SDL_Y2  22
#define ART_TITLE_STAR_SDL_X3  688
#define ART_TITLE_STAR_SDL_Y3  66
#define ART_TITLE_STAR_SDL_X4  914
#define ART_TITLE_STAR_SDL_Y4  6
#define ART_TITLE_STAR_SDL_X5  1116
#define ART_TITLE_STAR_SDL_Y5  24

/* On SDL they breathe too: sheet sdl/titlebreath, a cell a robot from left to
 * right, a row for each frame (half way, breathed out). Copied plain, as above;
 * the title itself is the breath held. The cells touch neither each other nor
 * ART_TITLE_FREE_SDL, so each robot has his own time; the first and the last reach
 * past the window's edges, where the sheet is black. In them the
 * eyes are open: a robot blinks only at rest. */
#define ART_TITLE_BREATHS         2
#define ART_TITLE_BREATH_SDL_W    204
#define ART_TITLE_BREATH_SDL_H    256
#define ART_TITLE_BREATH_SDL_X0   (-24)
#define ART_TITLE_BREATH_SDL_Y0   346
#define ART_TITLE_BREATH_SDL_X1   180
#define ART_TITLE_BREATH_SDL_Y1   410
#define ART_TITLE_BREATH_SDL_X2   902
#define ART_TITLE_BREATH_SDL_Y2   402
#define ART_TITLE_BREATH_SDL_X3   1106
#define ART_TITLE_BREATH_SDL_Y3   336

/* The window is the 15 x 13 tile field plus a panel to its right: 5 tiles
 * wide, but 152 px on the Mac SE, where field and panel fill the 512 px
 * screen. Drawing code takes the panel as winWidth - playWidth. */
#define ART_PANEL_TILES     5
#define ART_SE_PANEL_W      152
#define ART_SE_WIN_W        512
#define ART_SE_WIN_H        312

#endif /* ARTDEFS_H */
