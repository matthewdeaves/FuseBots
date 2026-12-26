/*
 * coredefs.h -- Portable gameplay constants (no Toolbox, no platform).
 *
 * These are pure integer constants that the gameplay core (tilemap parsing,
 * collision, bombs, movement, win condition) reasons about. Keeping them free
 * of any Mac Toolbox dependency lets those core units compile and be unit
 * tested on the host with native gcc, not just cross-compiled for a Mac.
 * game.h includes this; nothing here needs game.h.
 */
#ifndef COREDEFS_H
#define COREDEFS_H

/* ---- Grid Constants ---- */
#define MAP_COLS        15
#define MAP_ROWS        13
#define MAX_GRID_COLS   16      /* MAP_COLS and one: a row is found with a shift */
#define MAX_GRID_ROWS   MAP_ROWS

/* A row of the map as bits: bit c is column c. MAP_COLS must fit. */
typedef unsigned short TileBits;

/* A row that is looked through each frame is 16 bytes long, and starts on an
 * even address: ANY4 looks at four of its tiles in one go. */
#define ROW_BYTES       16
#ifdef __GNUC__
typedef unsigned int __attribute__((may_alias, aligned(2))) FourTiles;
/* NOLINTNEXTLINE(bugprone-casting-through-void) ; as the type allows */
#define ANY4(p)         (*(const FourTiles *)(const void *)(p) != 0)
#define SAME4(p, q)     (*(const FourTiles *)(const void *)(p) == \
                         *(const FourTiles *)(const void *)(q))
#else
#define ANY4(p)         ((p)[0] | (p)[1] | (p)[2] | (p)[3])
#define SAME4(p, q)     ((p)[0] == (q)[0] && (p)[1] == (q)[1] && \
                         (p)[2] == (q)[2] && (p)[3] == (q)[3])
#endif

/* Tile size is set at runtime based on screen dimensions:
 * 32x32 for 640x480+ (color Macs), 24x24 for 512x342 (Mac SE).
 * These are the defaults for color Macs. */
#define TILE_SIZE_LARGE 32
#define TILE_SIZE_SMALL 24


/* ---- Tile Types ---- */
#define TILE_FLOOR      0
#define TILE_WALL       1
#define TILE_BLOCK      2

/* ---- Directions ---- */
#define DIR_UP          1
#define DIR_DOWN        2
#define DIR_LEFT        3
#define DIR_RIGHT       4

/* ---- Timing ---- */
#define FRAME_TICKS     1   /* At most one update a tick (~60 fps) */
#define EVENT_TICKS     0   /* WaitNextEvent sleep (0 = don't yield) */

/* ---- Chance ---- */
/* The next of a row of numbers, 32 bits: use the upper ones. Every machine of
 * a match has to draw the same, so there is this one. */
#define RANDOM_STEP(v)  (((v) * 1103515245UL + 12345UL) & 0xFFFFFFFFUL)

/* ---- Player / Bomb Limits ---- */
#define MAX_PLAYERS     4
#define CLOSE_RINGS     3   /* walled first; then the middle field rests */
#define MAX_BOMBS       32  /* bomb id = slot * 8 + n */

/* ---- Tile grid ---- */
typedef struct {
    short cols;
    short rows;
    unsigned char tiles[MAX_GRID_ROWS][MAX_GRID_COLS];
} TileMap;

/* What is asked for every sprite in every frame: both sides fit 16 bits and are
 * not negative, so these are one hardware divide each on a 68000 and not a call
 * to the 32-bit routine. */
#define DIV16(a, b) ((unsigned short)((unsigned short)(a) / (unsigned short)(b)))
#define MOD16(a, b) ((unsigned short)((unsigned short)(a) % (unsigned short)(b)))

#endif /* COREDEFS_H */
