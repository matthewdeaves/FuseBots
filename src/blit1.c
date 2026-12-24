/*
 * blit1.c -- see blit1.h. Word access only, so it is safe on a 68000
 * (even addresses) and behaves the same on a little-endian test host.
 */
#include "blit1.h"
#include <stddef.h>
#include <string.h>

/* A long of pixels at a word address, and the type says so (aligned). The
 * 68000 and the PowerPC hold it in pixel order; a little-endian test host has
 * to put the two words together. */
#if defined(__GNUC__) && defined(__BYTE_ORDER__) \
    && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
typedef unsigned int __attribute__((may_alias, aligned(2))) Pixels32;
#define LOAD32(p)     (*(const Pixels32 *)(p))
#define STORE32(p, v) (*(Pixels32 *)(p) = (v))
#else
#ifdef __GNUC__
typedef unsigned int __attribute__((may_alias, aligned(2))) Pixels32;
#else
typedef unsigned int Pixels32;
#endif
#define LOAD32(p)     (((unsigned int)(p)[0] << 16) | (unsigned int)(p)[1])
#define STORE32(p, v) ((p)[0] = (unsigned short)((v) >> 16), \
                       (p)[1] = (unsigned short)(v))
#endif

#ifdef __GNUC__
typedef unsigned short __attribute__((may_alias)) Pixels16;
#else
typedef unsigned short Pixels16;
#endif

/* Copies up to this many bytes a row go down the columns. */
#define NARROW 9

/* Takes off what lies above, below or right of the surface. FALSE when
 * nothing of the cell is on it. */
static int ClipToSurf(const Blit1Surf *dst, short x, short *y, Blit1Src *c)
{
    if (*y < 0) {
        c->h = (short)(c->h + *y);
        c->bits -= (long)*y * c->rowWords;
        if (c->mask != NULL) c->mask -= (long)*y * c->rowWords;
        *y = 0;
    }
    if (*y + c->h > dst->height) c->h = (short)(dst->height - *y);
    if (x + c->w > dst->width) c->w = (short)(dst->width - x);
    return c->h > 0 && c->w > 0 && x + c->w > 0;
}

/* Which of the three words a cell can reach, starting at word, lie on the
 * surface: bits 0 to 2. */
static int WordsOnSurf(short word, short rowWords)
{
    int i, cols = 0;

    for (i = 0; i < 3; i++) {
        if (word + i >= 0 && word + i < rowWords) cols |= 1 << i;
    }
    return cols;
}

/* One cell laid out for the row loops. */
typedef struct {
    const unsigned short *bits, *mask;  /* mask NULL: opaque */
    unsigned short *d;                  /* first word touched, first row */
    short srcRowWords, dstRowWords, h, shift;
    unsigned int wide;                  /* the w leftmost bits of the cell */
} Rows;

/* cppcheck does not see what the assembler writes through its pointers. */
/* cppcheck-suppress-begin constParameterPointer */
/* cppcheck-suppress-begin constVariablePointer */

#if defined(__GNUC__) && defined(__mc68000__)
/* RowsLong for a masked cell, as the loop a 68000 can run best: GCC keeps the
 * row steps on the stack and tests the mask pointer every row. The row is the
 * same as the C's below. h > 0; shift 0 to 15. */
#define ROW_IN \
        "1: move.l (%[mask]),%[m]\n\t" \
        "and.l %[wide],%[m]\n\t" \
        "move.l (%[bits]),%[s]\n\t" \
        "and.l %[m],%[s]\n\t"
#define ROW_SHIFT \
        "lsr.l %[shift],%[m]\n\t" \
        "lsr.l %[shift],%[s]\n\t"
#define ROW_OUT \
        "not.l %[m]\n\t" \
        "and.l (%[d]),%[m]\n\t" \
        "or.l %[s],%[m]\n\t" \
        "move.l %[m],(%[d])\n\t" \
        "adda.l %[srcStep],%[mask]\n\t" \
        "adda.l %[srcStep],%[bits]\n\t" \
        "adda.l %[dstStep],%[d]\n\t" \
        "dbra %[n],1b"
#define ROWS(body) \
    __asm__ volatile(body \
        : [mask] "+a" (mask), [bits] "+a" (bits), [d] "+a" (d), \
          [n] "+d" (n), [m] "=&d" (m), [s] "=&d" (s) \
        : [wide] "d" (wide), [shift] "d" (shift), [srcStep] "r" (srcStep), \
          [dstStep] "r" (dstStep) \
        : "cc", "memory")
static void MaskedLong(const Rows *r)
{
    const unsigned short *bits = r->bits, *mask = r->mask;
    unsigned short *d = r->d;
    long srcStep = (long)r->srcRowWords * 2, dstStep = (long)r->dstRowWords * 2;
    unsigned int wide = r->wide, m, s;
    unsigned int shift = (unsigned int)r->shift;
    short n = (short)(r->h - 1);            /* dbra counts down to -1 */

    if (shift == 0) ROWS(ROW_IN ROW_OUT);   /* tiles in even columns */
    else ROWS(ROW_IN ROW_SHIFT ROW_OUT);
}
#undef ROW_IN
#undef ROW_SHIFT
#undef ROW_OUT
#undef ROWS
#endif

/* The three loops over rows begin alike: the mask is asked for in each, and a
 * call a row would cost more than the row. */

/* The cell ends within 32 pixels of the first word, as every cell on a tile
 * boundary does: one long a row, two shifts. */
static void RowsLong(const Rows *r)
{
    const unsigned short *bits = r->bits, *mask = r->mask;
    unsigned short *d = r->d;
    unsigned int wide = r->wide, m = wide, s;
    short h = r->h, shift = r->shift;

#if defined(__GNUC__) && defined(__mc68000__)
    if (mask != NULL) {
        MaskedLong(r);
        return;
    }
#endif
    for (; h > 0; h--) {
        if (mask != NULL) {
            m = LOAD32(mask) & wide;
            mask += r->srcRowWords;
        }
        if (m != 0) {
            unsigned int under = ~(m >> shift);
            s = (LOAD32(bits) & m) >> shift;
            s |= LOAD32(d) & under;
            STORE32(d, s);
        }
        bits += r->srcRowWords;
        d += r->dstRowWords;
    }
}

/* It reaches into a third word: the same long, and the rest after it. */
static void RowsSpill(const Rows *r)
{
    const unsigned short *bits = r->bits, *mask = r->mask;
    unsigned short *d = r->d;
    unsigned int wide = r->wide, m = wide, s;
    short h = r->h, shift = r->shift, back = (short)(16 - r->shift);

    for (; h > 0; h--) {
        if (mask != NULL) {
            m = LOAD32(mask) & wide;
            mask += r->srcRowWords;
        }
        if (m != 0) {
            unsigned int under, over;
            unsigned short last;

            s = LOAD32(bits) & m;
            under = ~(m >> shift);
            over = (LOAD32(d) & under) | (s >> shift);
            STORE32(d, over);
            /* shift is 1 to 15 here, so the low word of a left shift by
             * 16 - shift is what fell off the long */
            last = (unsigned short)(m << back);
            if (last != 0) {
                d[2] = (unsigned short)((d[2] & ~last)
                                        | (unsigned short)(s << back));
            }
        }
        bits += r->srcRowWords;
        d += r->dstRowWords;
    }
}

/* A cell hanging off the left or right edge: word by word. */
static void RowsEdge(const Rows *r, int cols)
{
    const unsigned short *bits = r->bits, *mask = r->mask;
    unsigned short *d = r->d;
    unsigned int wide = r->wide, m = wide, s;
    short h = r->h, shift = r->shift;
    int i;

    for (; h > 0; h--) {
        if (mask != NULL) {
            m = LOAD32(mask) & wide;
            mask += r->srcRowWords;
        }
        s = LOAD32(bits) & m;
        for (i = 0; i < 3; i++) {
            unsigned short mw, sw;

            if (!(cols & (1 << i))) continue;
            if (i == 2) {
                mw = (unsigned short)(m << (16 - shift));
                sw = (unsigned short)(s << (16 - shift));
            } else {
                short down = (short)(i == 0 ? 16 + shift : shift);
                mw = (unsigned short)(m >> down);
                sw = (unsigned short)(s >> down);
            }
            if (mw != 0) d[i] = (unsigned short)((d[i] & ~mw) | sw);
        }
        bits += r->srcRowWords;
        d += r->dstRowWords;
    }
}

void Blit1_Cell(const Blit1Surf *dst, short x, short y, const Blit1Src *src)
{
    Blit1Src cell = *src;
    Rows r;
    short word;

    if (!ClipToSurf(dst, x, &y, &cell)) return;
    r.bits = cell.bits;
    r.mask = cell.mask;
    r.srcRowWords = cell.rowWords;
    r.dstRowWords = dst->rowWords;
    r.h = cell.h;
    r.wide = cell.w >= 32 ? 0xFFFFFFFFU : 0xFFFFFFFFU << (32 - cell.w);
    /* floor(x / 16) without relying on signed shifts; x > -32 here */
    word = (short)((x + 32) / 16 - 2);
    r.shift = (short)(x - word * 16);
    r.d = dst->base + (long)y * dst->rowWords + word;

    if (word >= 0 && word + 2 <= dst->rowWords && r.shift + cell.w <= 32) {
        RowsLong(&r);
    } else if (word >= 0 && word + 3 <= dst->rowWords && r.shift > 0) {
        RowsSpill(&r);
    } else {
        RowsEdge(&r, WordsOnSurf(word, dst->rowWords));
    }
}

/* ---- Packed cells ---- */

void Blit1_Pack(const Blit1Src *cell, unsigned int *pairs, long half,
                Blit1Packed *out)
{
    const unsigned short *bits = cell->bits, *mask = cell->mask;
    unsigned int wide = 0xFFFFFFFFU << (32 - cell->w);
    short r, last = -1;

    out->first = 0;
    for (r = 0; r < cell->h; r++) {
        unsigned int m = LOAD32(mask) & wide, s = LOAD32(bits) & m;

        if (m != 0) {
            if (last < 0) out->first = r;
            last = r;
        }
        pairs[r * 2] = ~m;
        pairs[r * 2 + 1] = s;
        pairs[half + r * 2] = ~(m >> 8);
        pairs[half + r * 2 + 1] = s >> 8;
        bits += cell->rowWords;
        mask += cell->rowWords;
    }
    out->pair = pairs + out->first * 2;
    out->rows = (short)(last < 0 ? 0 : last - out->first + 1);
}

#define QUOTE(n)    QUOTED(n)
#define QUOTED(n)   #n

/* n rows, 0 < n <= BLIT1_PACK_H; step is the bytes from one to the next. */
#if defined(__GNUC__) && defined(__mc68000__)
static void PairsStraight(const unsigned int *pair, unsigned short *d,
                          long step, short n)
{
    unsigned int m;
    long skip = (short)((BLIT1_PACK_H - n) * 10);  /* bytes: a row is five words */

    /* 60 cycles a row and none for a loop */
    __asm__ volatile(
        "jmp 1f(%%pc,%[skip].l)\n"
        "1:\n\t"
        ".rept " QUOTE(BLIT1_PACK_H) "\n\t"
        "move.l (%[pair])+,%[m]\n\t"
        "and.l (%[d]),%[m]\n\t"
        "or.l (%[pair])+,%[m]\n\t"
        "move.l %[m],(%[d])\n\t"
        "adda.l %[step],%[d]\n\t"
        ".endr"
        : [pair] "+a" (pair), [d] "+a" (d), [m] "=&d" (m)
        : [step] "r" (step), [skip] "d" (skip)
        : "cc", "memory");
}

static void PairsRight(const unsigned int *pair, unsigned short *d, long step,
                       short n, short shift)
{
    unsigned int m, s;

    n--;
    __asm__ volatile(
        "1: move.l (%[pair])+,%[m]\n\t"
        "ror.l %[shift],%[m]\n\t"
        "and.l (%[d]),%[m]\n\t"
        "move.l (%[pair])+,%[s]\n\t"
        "lsr.l %[shift],%[s]\n\t"
        "or.l %[s],%[m]\n\t"
        "move.l %[m],(%[d])\n\t"
        "adda.l %[step],%[d]\n\t"
        "dbra %[n],1b"
        : [pair] "+a" (pair), [d] "+a" (d), [n] "+d" (n), [m] "=&d" (m),
          [s] "=&d" (s)
        : [step] "r" (step), [shift] "d" (shift)
        : "cc", "memory");
}

static void PairsLeft(const unsigned int *pair, unsigned short *d, long step,
                      short n, short left)
{
    unsigned int m, s, t, u;
    short low = (short)((1 << left) - 1);

    n--;
    __asm__ volatile(
        "1: move.l (%[pair])+,%[m]\n\t"
        "rol.l %[left],%[m]\n\t"
        "move.l (%[pair])+,%[s]\n\t"
        "rol.l %[left],%[s]\n\t"
        "move.b %[low],%[t]\n\t"        /* the byte before the long */
        "not.b %[t]\n\t"
        "or.b %[m],%[t]\n\t"
        "and.b 1(%[d]),%[t]\n\t"
        "move.b %[s],%[u]\n\t"
        "and.b %[low],%[u]\n\t"
        "or.b %[u],%[t]\n\t"
        "move.b %[t],1(%[d])\n\t"
        "eor.b %[u],%[s]\n\t"           /* and the long */
        "or.b %[low],%[m]\n\t"
        "and.l 2(%[d]),%[m]\n\t"
        "or.l %[s],%[m]\n\t"
        "move.l %[m],2(%[d])\n\t"
        "adda.l %[step],%[d]\n\t"
        "dbra %[n],1b"
        : [pair] "+a" (pair), [d] "+a" (d), [n] "+d" (n), [m] "=&d" (m),
          [s] "=&d" (s), [t] "=&d" (t), [u] "=&d" (u)
        : [step] "a" (step), [left] "d" (left), [low] "d" (low)
        : "cc", "memory");
}
#else
static void PairsStraight(const unsigned int *pair, unsigned short *d,
                          long step, short n)
{
    for (; n > 0; n--, pair += 2, d += step / 2) {
        unsigned int v = (LOAD32(d) & pair[0]) | pair[1];

        STORE32(d, v);
    }
}

/* 1 to 7 pixels right: the cell's last 8 columns are empty, so ones come
 * round into the mask. */
static void PairsRight(const unsigned int *pair, unsigned short *d, long step,
                       short n, short shift)
{
    for (; n > 0; n--, pair += 2, d += step / 2) {
        unsigned int m = (pair[0] >> shift) | (pair[0] << (32 - shift));
        unsigned int v = (LOAD32(d) & m) | (pair[1] >> shift);

        STORE32(d, v);
    }
}

/* It starts in the last `left` pixels of the first word, 1 to 7 of them, and
 * the rest is in the long after it. */
static void PairsLeft(const unsigned int *pair, unsigned short *d, long step,
                      short n, short left)
{
    unsigned int low = (1U << left) - 1;

    for (; n > 0; n--, pair += 2, d += step / 2) {
        unsigned int m = (pair[0] << left) | (pair[0] >> (32 - left));
        unsigned int s = (pair[1] << left) | (pair[1] >> (32 - left));
        unsigned int v = (LOAD32(d + 1) & (m | low)) | (s & ~low);

        d[0] = (unsigned short)((d[0] & (m | ~low)) | (s & low));
        STORE32(d + 1, v);
    }
}
#endif

static void Pairs(const unsigned int *pair, long half, unsigned short *d,
                  long step, short rows, short shift)
{
    if (shift == 8) pair += half;
    if (!(shift & 7)) PairsStraight(pair, d, step, rows);
    else if (shift < 8) PairsRight(pair, d, step, rows, shift);
    else PairsLeft(pair, d, step, rows, (short)(16 - shift));
}

/* Rows of the cell left out at its top: the plan has the lower part of it, or
 * it starts above the surface. y is where the rows of the cell start. */
static short RowsCut(const Blit1Sheet *sheet, const PlanSprite *q,
                     short first, short *y)
{
    short cut = (short)(sheet->h - q->h - first);

    *y = (short)(q->y - cut);
    if (cut < 0) cut = 0;
    if ((short)(*y + cut) < 0) cut = (short)-*y;
    *y = (short)(*y + cut);
    return cut;
}

/* One loop over all of a frame's sprites, with the parts that follow in it:
 * with a call for each, half the time of one was getting there. All sums fit
 * 16 bits. */
short Blit1_DrawList(const Blit1Surf *dst, const Blit1Sheet *sheets,
                     const FramePlan *plan, short from)
{
    const PlanSprite *q = Plan_Sprites(plan) + from;
    const unsigned char *draw = plan->draw + from;
    short count = plan->count, rowWords = dst->rowWords;
    unsigned short last = (unsigned short)((rowWords - 2) * 16);
    long step = (long)rowWords * 2;

    for (; from < count; from++, q++) {
        const Blit1Sheet *sheet;
        const Blit1Packed *cell;
        const unsigned int *pair;
        short x, y, rows, room;

        if (!*draw++) continue;
        x = q->x;
        sheet = &sheets[q->which & (BLIT1_SHEETS - 1)];
        /* no packed cell, or not wholly on the surface; from `last` on its
         * two longs may not be, and below 0 is more */
        if ((q->which & BLIT1_FAINT) || q->col >= sheet->cols
            || q->row >= sheet->rows || (unsigned short)x >= last
            || (short)(x + q->w) > dst->width) return from;
        cell = sheet->cells + q->col;
        if (q->row) cell += (short)(q->row * sheet->cols);
        pair = cell->pair;
        rows = cell->rows;
        y = (short)(q->y + cell->first);
        if (y < 0 || q->h != sheet->h) {
            short cut = RowsCut(sheet, q, cell->first, &y);

            pair += cut * 2;
            rows = (short)(rows - cut);
        }
        room = (short)(dst->height - y);
        if (rows > room) rows = room;
        if (rows <= 0) continue;
        Pairs(pair, sheet->half, dst->base + (long)y * rowWords + (x >> 4),
              step, rows, (short)(x & 15));
    }
    return count;
}

/* One Mac SE tile, three bytes a row: a word and a byte, whichever has the
 * even address first. Going along each row once beats going down it twice. */
static void CopyThree(unsigned char *d, short dstRowBytes,
                      const unsigned char *s, short srcRowBytes,
                      short odd, short rows)
{
    long dstSkip = dstRowBytes - 3, srcSkip = srcRowBytes - 3;
#if defined(__GNUC__) && defined(__mc68000__)
    short odds = (short)(rows & 3), n = (short)(rows >> 2);

/* four rows to a turn: a tile is 24, and the loop costs a fifth of a row */
#define ROW(first, second) \
        first " (%[s])+,(%[d])+\n\t" \
        second " (%[s])+,(%[d])+\n\t" \
        "adda.l %[srcSkip],%[s]\n\t" \
        "adda.l %[dstSkip],%[d]\n\t"
#define LOOP(count, body) \
    __asm__ volatile( \
        "1: " body "subq.w #1,%[n]\n\t" "bne.s 1b" \
        : [s] "+a" (s), [d] "+a" (d), [n] "+d" (count) \
        : [srcSkip] "r" (srcSkip), [dstSkip] "r" (dstSkip) \
        : "cc", "memory")
#define THREE(first, second) \
    do { \
        if (odds) LOOP(odds, ROW(first, second)); \
        if (n) LOOP(n, ROW(first, second) ROW(first, second) \
                       ROW(first, second) ROW(first, second)); \
    } while (0)

    if (odd) THREE("move.b", "move.w");
    else THREE("move.w", "move.b");
#undef ROW
#undef LOOP
#undef THREE
#else
    do {
        if (odd) *d++ = *s++;
        *(Pixels16 *)d = *(const Pixels16 *)s;
        d += 2;
        s += 2;
        if (!odd) *d++ = *s++;
        d += dstSkip;
        s += srcSkip;
    } while (--rows > 0);
#endif
}

/* A few bytes a row, as two Mac SE tiles are (six): each unit in a loop of
 * its own down the rows, so that no row asks again what shape it is. Copies
 * exactly the bytes from first; a long needs only an even address here. */
static void CopyNarrow(unsigned char *dst, short dstRowBytes,
                       const unsigned char *src, short srcRowBytes,
                       short n, short odd, short rows)
{
    unsigned char *d;
    const unsigned char *s;
    short k;

#define STRIP(type, bytes) \
    do { \
        d = dst; \
        s = src; \
        for (k = rows; k > 0; k--) { \
            *(type *)d = *(const type *)s; \
            d += dstRowBytes; \
            s += srcRowBytes; \
        } \
        dst += (bytes); \
        src += (bytes); \
        n = (short)(n - (bytes)); \
    } while (0)

    if (odd) STRIP(unsigned char, 1);
    while (n >= 4) STRIP(Pixels32, 4);
    if (n >= 2) STRIP(Pixels16, 2);
    if (n > 0) STRIP(unsigned char, 1);
#undef STRIP
}

void Copy_Rect(unsigned char *dst, short dstRowBytes,
               const unsigned char *src, short srcRowBytes,
               short first, short end, short rows)
{
    short n = (short)(end - first);
    short odd, pair, rest, fours, ones, tail, k, dstSkip, srcSkip;
    Pixels32 *d;
    const Pixels32 *s;

    if (n <= 0 || rows <= 0) return;
    /* a byte to get even, a word to get to a long boundary */
    odd = (short)(first & 1);
    rest = (short)(n - odd);
    pair = (short)((((first + odd) & 2) && rest >= 2) ? 2 : 0);
    rest = (short)(rest - pair);
    tail = (short)(rest & 3);
    fours = (short)(rest >> 4);
    ones = (short)((rest >> 2) & 3);
    dst += first;
    src += first;
    if (n == 3) {
        CopyThree(dst, dstRowBytes, src, srcRowBytes, odd, rows);
        return;
    }
    if (n <= NARROW) {
        CopyNarrow(dst, dstRowBytes, src, srcRowBytes, n, odd, rows);
        return;
    }
    dstSkip = (short)(dstRowBytes - n);
    srcSkip = (short)(srcRowBytes - n);
    for (; rows > 0; rows--) {
        if (odd) *dst++ = *src++;
        if (pair) {
            *(unsigned short *)dst = *(const unsigned short *)src;
            dst += 2;
            src += 2;
        }
        d = (Pixels32 *)dst;
        s = (const Pixels32 *)src;
        for (k = fours; k > 0; k--) {
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
        }
        for (k = ones; k > 0; k--) *d++ = *s++;
        dst = (unsigned char *)d;
        src = (const unsigned char *)s;
        if (tail & 2) {
            *(unsigned short *)dst = *(const unsigned short *)src;
            dst += 2;
            src += 2;
        }
        if (tail & 1) *dst++ = *src++;
        dst += dstSkip;
        src += srcSkip;
    }
}

/* ---- Mac SE tiles ---- */

/* One tile, or two side by side, SE_TILE rows: three or six bytes a row, in
 * the widest pieces that start on even addresses. The skips are what is left
 * of a row after them. Asked for some fifty times a frame. */
#if defined(__GNUC__) && defined(__mc68000__)
#define SKIP    "adda.l %[srcSkip],%[s]\n\t" "adda.l %[dstSkip],%[d]\n\t"
#define MOVE(size)  "move." size " (%[s])+,(%[d])+\n\t"
#define TILE(row) \
    __asm__ volatile( \
        ".rept " QUOTE(SE_TILE) "\n\t" row SKIP ".endr" \
        : [s] "+a" (s), [d] "+a" (d) \
        : [srcSkip] "r" (srcSkip), [dstSkip] "r" (dstSkip) \
        : "cc", "memory")

static void TileOne(unsigned char *d, long dstSkip, const unsigned char *s,
                    long srcSkip, short odd)
{
    if (odd) TILE(MOVE("b") MOVE("w"));
    else TILE(MOVE("w") MOVE("b"));
}

static void TileTwo(unsigned char *d, long dstSkip, const unsigned char *s,
                    long srcSkip, short odd)
{
    if (odd) TILE(MOVE("b") MOVE("l") MOVE("b"));
    else TILE(MOVE("l") MOVE("w"));
}

/* 28 cycles a row, where TileOne takes 40. d and s are even. */
static void TileLong(unsigned char *d, const unsigned char *s)
{
#define ROW(n)   "move.l " #n "*64(%[s]),"  #n "*64(%[d])\n\t"
#define FOUR(a, b, c, e)  ROW(a) ROW(b) ROW(c) ROW(e)
    __asm__ volatile(
        FOUR(0, 1, 2, 3) FOUR(4, 5, 6, 7) FOUR(8, 9, 10, 11)
        FOUR(12, 13, 14, 15) FOUR(16, 17, 18, 19) FOUR(20, 21, 22, 23)
        : : [s] "a" (s), [d] "a" (d) : "cc", "memory");
#undef FOUR
#undef ROW
}
#undef SKIP
#undef MOVE
#undef TILE
#else
static void TileBytes(unsigned char *d, long dstStep, const unsigned char *s,
                      long srcStep, short n)
{
    short r;

    for (r = 0; r < SE_TILE; r++, d += dstStep, s += srcStep)
        memcpy(d, s, (size_t)n);
}
#define TileOne(d, dstSkip, s, srcSkip, odd) \
    ((void)(odd), TileBytes(d, (dstSkip) + 3, s, (srcSkip) + 3, 3))
#define TileTwo(d, dstSkip, s, srcSkip, odd) \
    ((void)(odd), TileBytes(d, (dstSkip) + 6, s, (srcSkip) + 6, 6))
#define TileLong(d, s)  TileBytes(d, SE_ROW, s, SE_ROW, 4)
#endif

void Copy_Tiles(unsigned char *dst, short dstRowBytes,
                const unsigned char *src, short srcRowBytes,
                const TileBits *grid, short rows)
{
    long dstDown = (long)dstRowBytes * SE_TILE;
    long srcDown = (long)srcRowBytes * SE_TILE;
    unsigned char *d;
    const unsigned char *s;
    TileBits left;
    short odd, wide;

    for (; rows > 0; rows--, dst += dstDown, src += srcDown) {
        left = *grid++;
        for (d = dst, s = src, odd = 0; left; ) {
            wide = 1;
            if ((left & 3) == 3) {
                TileTwo(d, dstRowBytes - 6L, s, srcRowBytes - 6L, odd);
                wide = 2;
            } else if (left & 1) {
                TileOne(d, dstRowBytes - 3L, s, srcRowBytes - 3L, odd);
            }
            if (wide == 2) {
                d += 6;
                s += 6;
                left >>= 2;
            } else {
                d += 3;
                s += 3;
                left >>= 1;
                odd ^= 1;
            }
        }
    }
}

void Show_Tiles(unsigned char *dst, const unsigned char *src,
                const TileBits *grid, short rows)
{
    unsigned char *d;
    const unsigned char *s;
    TileBits left;
    short odd;

    for (; rows > 0; rows--, dst += SE_ROW * SE_TILE, src += SE_ROW * SE_TILE) {
        for (left = *grid++, d = dst, s = src, odd = 0; left; ) {
            if ((left & 3) == 3) {
                TileTwo(d, SE_ROW - 6L, s, SE_ROW - 6L, odd);
                d += 6;
                s += 6;
                left >>= 2;
                continue;
            }
            /* an odd one starts on an odd byte: from the one before it */
            if (left & 1) TileLong(d - odd, s - odd);
            d += 3;
            s += 3;
            left >>= 1;
            odd ^= 1;
        }
    }
}

short Iris_Half(short radius, short dy)
{
    long left;
    long root = 0;
    long bit = 1L << 22;

    if (dy < 0) dy = (short)-dy;
    if (dy >= radius) return 0;
    left = (long)radius * radius - (long)dy * dy;
    /* integer square root: shifts and adds, no divide */
    while (bit > left) bit >>= 2;
    while (bit != 0) {
        if (left >= root + bit) {
            left -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return (short)root;
}

void Dirty_NextRun(TileBits *row, short *start, short *len)
{
    TileBits left = *row;
    short c = 0, n = 0;

    while (!(left & 0xFF)) {
        left >>= 8;
        c = (short)(c + 8);
    }
    while (!(left & 1)) {
        left >>= 1;
        c++;
    }
    do {
        left >>= 1;
        n++;
    } while (left & 1);
    *start = c;
    *len = n;
    /* adding the run's lowest bit carries the whole of it away */
    *row &= (TileBits)(*row + (*row & -*row));
}

/* Whether row has exactly this run: set, and clear either side. */
static int SameRun(TileBits row, TileBits run)
{
    TileBits either = (TileBits)(run | (run << 1) | (run >> 1));

    return (row & either) == run;
}

int Dirty_TakeBlock(TileBits *grid, short rows, DirtyBlock *b)
{
    TileBits *row = grid + b->row;
    TileBits run, rest;

    for (; b->row < rows; b->row++, row++) {
        if (!*row) continue;
        rest = *row;
        Dirty_NextRun(&rest, &b->col, &b->width);
        run = (TileBits)(*row ^ rest);
        b->height = 0;
        do {
            *row++ ^= run;
            b->height++;
        } while (b->row + b->height < rows && SameRun(*row, run));
        return 1;
    }
    return 0;
}

int Clip_Cell(CellClip *c, short boundW, short boundH)
{
    if (c->dx < 0) {
        c->sx = (short)(c->sx - c->dx);
        c->w = (short)(c->w + c->dx);
        c->dx = 0;
    }
    if (c->dy < 0) {
        c->sy = (short)(c->sy - c->dy);
        c->h = (short)(c->h + c->dy);
        c->dy = 0;
    }
    if (c->dx + c->w > boundW) c->w = (short)(boundW - c->dx);
    if (c->dy + c->h > boundH) c->h = (short)(boundH - c->dy);
    return c->w > 0 && c->h > 0;
}

unsigned long Band_Sum(const void *p, long bytes)
{
    const unsigned int *w = (const unsigned int *)p;
    unsigned long sum = 5381UL;
    long n = bytes / (long)sizeof(unsigned int);

    for (; n > 0; n--) {
        sum = (sum << 5) + sum + *w++;
    }
    return sum;
}

/* One row of a part laid out on the surface's words. */
typedef struct {
    short words;                /* of the surface, touched */
    short at;                   /* the picture's word of the first; -1 too */
    short shift;                /* 0 to 15 */
    short rowWords;             /* of the picture */
    unsigned short first, last; /* the part's pixels of the end words */
} PartRow;

/* The picture's 16 pixels that fall on each word in turn: its own words
 * when nothing shifts, else made in `out`.  Nothing outside its row is
 * read. */
static const unsigned short *PartLine(const PartRow *r,
                                      const unsigned short *s,
                                      unsigned short *out)
{
    short i, inside, n = r->words, back = (short)(16 - r->shift);
    const unsigned short *p;
    unsigned short now, next;

    if (r->shift == 0) return s + r->at;
    now = r->at >= 0 ? s[r->at] : 0;
    p = s + r->at + 1;
    inside = (short)(r->rowWords - r->at - 1);  /* with a word after */
    if (inside > n) inside = n;
    for (i = 0; i < inside; i++) {
        next = *p++;
        out[i] = (unsigned short)((now << r->shift) | (next >> back));
        now = next;
    }
    for (; i < n; i++, now = 0) out[i] = (unsigned short)(now << r->shift);
    return out;
}

#define PART_WORDS 65           /* 1024 pixels and a shifted end */

/* one of a row's end words: only the pixels of `keep` */
static void PartEnd(unsigned short *d, unsigned short v, unsigned short m,
                    unsigned short keep, int how)
{
    v &= keep;
    switch (how) {
    case BLIT1_MASKED: *d = (unsigned short)((*d & ~(m & keep)) | v); break;
    case BLIT1_OR:     *d |= v; break;
    default:           *d &= (unsigned short)~v; break;
    }
}

/* the whole words between the ends */
static void PartMiddle(unsigned short *d, const unsigned short *v,
                       const unsigned short *m, short n, int how)
{
    switch (how) {
    case BLIT1_MASKED:
        for (; n > 0; n--, d++)
            *d = (unsigned short)((*d & ~*m++) | *v++);
        break;
    case BLIT1_OR:
        for (; n > 0; n--) *d++ |= *v++;
        break;
    default:
        for (; n > 0; n--) *d++ &= (unsigned short)~*v++;
        break;
    }
}

/* BLIT1_COPY, which is nearly all of a menu: one row's loop with no call in
 * it, for a 68000 spent more on the calls than on the few words. */
static void PartCopy(unsigned short *d, const unsigned short *s,
                     const PartRow *r, short h, short dstRow)
{
    unsigned short first = r->first, last = r->last;
    short n = (short)(r->words - 1), at = r->at, i;
    short back = (short)(16 - r->shift);
    int more = n <= r->rowWords - at - 1;   /* a word after the last one */
    const unsigned short *p;
    unsigned short *q;
    unsigned long two;

    for (; h > 0; h--, s += r->rowWords, d += dstRow) {
        q = d;
        if (r->shift == 0) {
            p = s + at;
            *q = (unsigned short)((*q & ~first) | (*p++ & first));
            if (n == 0) continue;
            for (i = (short)(n - 1); i > 0; i--) *++q = *p++;
            q++;
            *q = (unsigned short)((*q & ~last) | (*p & last));
            continue;
        }
        two = at >= 0 ? s[at] : 0;
        p = s + at + 1;
        two <<= 16;
        if (n > 0 || more) two |= *p++;
        *q = (unsigned short)((*q & ~first) | ((two >> back) & first));
        if (n == 0) continue;
        for (i = (short)(n - 1); i > 0; i--) {
            two = (two << 16) | *p++;
            *++q = (unsigned short)(two >> back);
        }
        two <<= 16;
        if (more) two |= *p;
        q++;
        *q = (unsigned short)((*q & ~last) | ((two >> back) & last));
    }
}

/* The other ways, a row read into words before it is laid on. */
static void PartMarked(unsigned short *d, const unsigned short *bits,
                       const unsigned short *mask, const PartRow *r, short h,
                       short dstRow, int how)
{
    unsigned short v[PART_WORDS], m[PART_WORDS];
    const unsigned short *pv, *pm = m;
    short end = (short)(r->words - 1);

    m[0] = m[end] = 0;          /* the ends' mask when there is none */
    v[0] = 0;                   /* for the analyzer: PartLine writes it */
    for (; h > 0; h--) {
        pv = PartLine(r, bits, v);
        if (how == BLIT1_MASKED) {
            pm = PartLine(r, mask, m);
            mask += r->rowWords;
        }
        PartEnd(d, pv[0], pm[0], r->first, how);
        if (end > 0) {
            PartMiddle(d + 1, pv + 1, pm + 1, (short)(end - 1), how);
            PartEnd(d + end, pv[end], pm[end], r->last, how);
        }
        bits += r->rowWords;
        d += dstRow;
    }
}

void Blit1_Part(const Blit1Surf *dst, short x, short y, const Blit1Image *src,
                const Blit1Cut *cut, int how)
{
    short sx = cut->sx, sy = cut->sy, w = cut->w, h = cut->h;
    const unsigned short *bits, *mask;
    unsigned short *d;
    PartRow r;
    short word, from;

    if (x < 0) { sx = (short)(sx - x); w = (short)(w + x); x = 0; }
    if (y < 0) { sy = (short)(sy - y); h = (short)(h + y); y = 0; }
    if (x + w > dst->width) w = (short)(dst->width - x);
    if (y + h > dst->height) h = (short)(dst->height - y);
    if (w <= 0 || h <= 0) return;

    word = (short)(x >> 4);
    r.words = (short)(((x + w - 1) >> 4) - word + 1);
    if (r.words < 1 || r.words > PART_WORDS) return;
    from = (short)(sx - (x & 15));  /* the picture's pixel on the first word */
    r.at = (short)(from < 0 ? -1 : from >> 4);
    r.shift = (short)(from & 15);
    r.rowWords = src->rowWords;
    r.first = (unsigned short)(0xFFFFU >> (x & 15));
    r.last = (unsigned short)(0xFFFFU << (15 - ((x + w - 1) & 15)));
    if (r.words == 1) r.first = r.last = (unsigned short)(r.first & r.last);

    d = dst->base + (long)y * dst->rowWords + word;
    bits = src->bits + (long)sy * src->rowWords;
    if (how == BLIT1_COPY) {
        PartCopy(d, bits, &r, h, dst->rowWords);
        return;
    }
    mask = how == BLIT1_MASKED ? src->mask + (long)sy * src->rowWords : bits;
    PartMarked(d, bits, mask, &r, h, dst->rowWords, how);
}

/* A block of the surface copied on across and then down, doubling, until it
 * fills wide x high: one row of a part is read before it is written. */
void Blit1_Repeat(const Blit1Surf *dst, short x, short y,
                  const Blit1Cut *block, short wide, short high)
{
    Blit1Image in;
    Blit1Cut cut;
    short done, n;

    if (block->w <= 0 || block->h <= 0) return;
    in.bits = dst->base;
    in.mask = 0;
    in.rowWords = dst->rowWords;
    cut.sx = x;
    cut.sy = y;
    cut.h = block->h < high ? block->h : high;
    for (done = block->w; done < wide; done = (short)(done + n)) {
        n = (short)(wide - done < done ? wide - done : done);
        cut.w = n;
        Blit1_Part(dst, (short)(x + done), y, &in, &cut, BLIT1_COPY);
    }
    cut.w = wide;
    for (done = block->h; done < high; done = (short)(done + n)) {
        n = (short)(high - done < done ? high - done : done);
        cut.h = n;
        Blit1_Part(dst, x, (short)(y + done), &in, &cut, BLIT1_COPY);
    }
}

/* cppcheck-suppress-end constVariablePointer */
/* cppcheck-suppress-end constParameterPointer */
