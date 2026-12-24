/*
 * blit1.h -- Pure parts of the classic renderer: the 1-bit blitter for the
 * Mac SE tier, dirty-tile runs, cell clipping and panel layout.
 * No Toolbox, host tested (tests/test_blit1.c).
 *
 * A 1-bit surface is an array of 16-bit words in QuickDraw order: bit 15 is
 * the leftmost pixel, 1 is black. Sprite cells are up to 32 pixels wide and
 * sit 32 pixels (two words) apart in their sheet, so a 24 px cell is padded:
 * the source is always word aligned, the destination may be any x.
 */
#ifndef BLIT1_H
#define BLIT1_H

#include "coredefs.h"
#include "frameplan.h"

typedef struct {
    unsigned short *base;
    short rowWords;     /* words from one row to the next */
    short width;        /* nothing is drawn at or right of this pixel */
    short height;       /* rows */
} Blit1Surf;

#define BLIT1_PITCH 32      /* pixels from one sheet cell to the next */

/* One cell of a sheet: w x h pixels (w <= 32), rows rowWords apart. A NULL
 * mask copies the cell opaque. */
typedef struct {
    const unsigned short *bits;
    const unsigned short *mask;
    short rowWords;
    short w, h;
} Blit1Src;

/* dst = (dst & ~mask) | (src & mask) at any pixel x, y, clipped on all four
 * sides. */
void Blit1_Cell(const Blit1Surf *dst, short x, short y, const Blit1Src *src);

/*
 * A masked cell made ready for the field, where a 68000 draws most of its
 * sprites: per row a long to AND the screen with and a long to OR into it.
 * pair is at the first row with anything in it, `first` rows down the cell.
 * As many longs further on (the caller's `half`) lie the same rows moved 8
 * pixels right, which is how a 24 px cell falls on every other tile.
 */
typedef struct {
    const unsigned int *pair;
    short first, rows;
} Blit1Packed;

#define BLIT1_PACK_W    24      /* the widest cell that can be packed */
#define BLIT1_PACK_H    36      /* and the highest */

/* Lays out a masked cell at pairs and pairs + half, cell->h * 2 longs each. */
void Blit1_Pack(const Blit1Src *cell, unsigned int *pairs, long half,
                Blit1Packed *out);

/* A sheet of packed cells, rows of cols of them, each h pixels high. No cols
 * when it has none. */
typedef struct {
    const Blit1Packed *cells;
    long half;
    unsigned char cols, rows;
    short h;
    short spare[2];             /* 16 bytes: an index is a shift */
} Blit1Sheet;

/* In PlanSprite's which: the sheet, and a sprite that is not drawn solid. */
#define BLIT1_SHEETS    64
#define BLIT1_FAINT     0x80

/* Draws the plan's sprites that are to be drawn, from number `from` on. A
 * sprite lower than its cell is the lower part of it. Returns the number of
 * the first that has to be drawn another way (no packed cell, faint, or over
 * a side of the surface), or the plan's count. */
short Blit1_DrawList(const Blit1Surf *dst, const Blit1Sheet *sheets,
                     const FramePlan *plan, short from);

/* How a part goes on: CopyBits' srcCopy, its srcBic with a mask and then
 * srcOr, its srcOr, its srcBic. */
enum { BLIT1_COPY, BLIT1_MASKED, BLIT1_OR, BLIT1_BIC };

/* A 1-bit picture: rows rowWords apart. mask is used by BLIT1_MASKED only. */
typedef struct {
    const unsigned short *bits, *mask;
    short rowWords;
} Blit1Image;

/* A w x h part of a picture, its top left at sx, sy. */
typedef struct { short sx, sy, w, h; } Blit1Cut;

/* The cut of the picture goes to x, y, at any pixel on
 * both sides, clipped to the surface.  The part itself lies in the picture.
 * For the menus' many small pieces, where CopyBits spends its time getting
 * ready. */
void Blit1_Part(const Blit1Surf *dst, short x, short y, const Blit1Image *src,
                const Blit1Cut *cut, int how);

/* The block->w x block->h pixels at (x, y), which must lie on the surface,
 * repeated across and down over wide x high.  block's sx and sy are unused. */
void Blit1_Repeat(const Blit1Surf *dst, short x, short y,
                  const Blit1Cut *block, short wide, short high);

/* Copy bytes [first, end) of each of so many rows from the same places in src.
 * The two sides have their own row bytes (the SE's field is narrower than its
 * frame), each a multiple of 4, and both start on even addresses; words and
 * longs are only touched at even ones, so a 68000 never sees an odd access. */
void Copy_Rect(unsigned char *dst, short dstRowBytes,
               const unsigned char *src, short srcRowBytes,
               short first, short end, short rows);

#define SE_TILE 24          /* pixels a side: three bytes a row */

/* Copy the tiles set in a grid (bit c of each of so many rows of tiles) from
 * the same places in src, byte exact. Both sides start on even addresses. */
void Copy_Tiles(unsigned char *dst, short dstRowBytes,
                const unsigned char *src, short srcRowBytes,
                const TileBits *grid, short rows);

#define SE_ROW 64           /* bytes from a row to the next on its screen */

/* The same onto the screen, SE_ROW bytes a row on both sides, where the two
 * already agree on the tiles beside those set: a tile alone goes as longs,
 * with 8 pixels of the one next to it. Bytes 0 to 3 * columns are touched. */
void Show_Tiles(unsigned char *dst, const unsigned char *src,
                const TileBits *grid, short rows);

/* Half the width of a circle of this radius, dy rows from its centre;
 * 0 outside it. radius up to 2000. */
short Iris_Half(short radius, short dy);

/* Take the lowest run of set bits out of *row, which must not be 0. */
void Dirty_NextRun(TileBits *row, short *start, short *len);

/* A rectangle of set cells: rows [row, row + height), columns likewise. */
typedef struct {
    short row, col, height, width;
} DirtyBlock;

/* Take the next block out of a grid of rows: a run, and the same run in the rows under it, so that a tall patch is
 * one copy. The cells taken are cleared. Start with row = 0; FALSE when none
 * is left. */
int Dirty_TakeBlock(TileBits *grid, short rows, DirtyBlock *b);

/* A blit from sx, sy to dx, dy. */
typedef struct {
    short dx, dy, sx, sy, w, h;
} CellClip;

/* Clip it to 0,0..boundW,boundH, moving the source origin to match. FALSE
 * when nothing is left. */
int Clip_Cell(CellClip *c, short boundW, short boundH);

/* Change detector for a block of bytes (length rounded down to longs). */
unsigned long Band_Sum(const void *p, long bytes);

#endif /* BLIT1_H */
