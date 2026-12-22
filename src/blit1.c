/*
 * blit1.c -- see blit1.h. Word access only, so it is safe on a 68000
 * (even addresses) and behaves the same on a little-endian test host.
 */
#include "blit1.h"
#include <stddef.h>
#include <string.h>

/* A long of pixels at a word address. The 68000 and the PowerPC hold it in
 * pixel order; a little-endian test host has to put the two words together. */
#if defined(__GNUC__) && defined(__BYTE_ORDER__) \
    && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
typedef unsigned int __attribute__((may_alias)) Pixels32;
#define LOAD32(p)     (*(const Pixels32 *)(p))
#define STORE32(p, v) (*(Pixels32 *)(p) = (v))
#else
#ifdef __GNUC__
typedef unsigned int __attribute__((may_alias)) Pixels32;
#else
typedef unsigned int Pixels32;
#endif
#define LOAD32(p)     (((unsigned int)(p)[0] << 16) | (unsigned int)(p)[1])
#define STORE32(p, v) ((p)[0] = (unsigned short)((v) >> 16), \
                       (p)[1] = (unsigned short)(v))
#endif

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

#if defined(__GNUC__) && defined(__mc68000__)
/* RowsLong for a masked cell, as the loop a 68000 can run best: GCC keeps the
 * row steps on the stack and tests the mask pointer every row. The row is the
 * same as the C's below. h > 0; shift 0 to 15. */
static void MaskedLong(const Rows *r)
{
    const unsigned short *bits = r->bits, *mask = r->mask;
    unsigned short *d = r->d;
    long srcStep = (long)r->srcRowWords * 2, dstStep = (long)r->dstRowWords * 2;
    unsigned int wide = r->wide, m, s;
    unsigned int shift = (unsigned int)r->shift;
    short n = (short)(r->h - 1);            /* dbra counts down to -1 */

    if (shift == 0) {                       /* tiles in even columns */
        __asm__ volatile(
            "1: move.l (%[mask]),%[m]\n\t"
            "and.l %[wide],%[m]\n\t"
            "move.l (%[bits]),%[s]\n\t"
            "and.l %[m],%[s]\n\t"
            "not.l %[m]\n\t"
            "and.l (%[d]),%[m]\n\t"
            "or.l %[s],%[m]\n\t"
            "move.l %[m],(%[d])\n\t"
            "adda.l %[srcStep],%[mask]\n\t"
            "adda.l %[srcStep],%[bits]\n\t"
            "adda.l %[dstStep],%[d]\n\t"
            "dbra %[n],1b"
            : [mask] "+a" (mask), [bits] "+a" (bits), [d] "+a" (d),
              [n] "+d" (n), [m] "=&d" (m), [s] "=&d" (s)
            : [wide] "d" (wide), [srcStep] "r" (srcStep),
              [dstStep] "r" (dstStep)
            : "cc", "memory");
        return;
    }
    __asm__ volatile(
        "1: move.l (%[mask]),%[m]\n\t"
        "and.l %[wide],%[m]\n\t"
        "move.l (%[bits]),%[s]\n\t"
        "and.l %[m],%[s]\n\t"
        "lsr.l %[shift],%[m]\n\t"
        "lsr.l %[shift],%[s]\n\t"
        "not.l %[m]\n\t"
        "and.l (%[d]),%[m]\n\t"
        "or.l %[s],%[m]\n\t"
        "move.l %[m],(%[d])\n\t"
        "adda.l %[srcStep],%[mask]\n\t"
        "adda.l %[srcStep],%[bits]\n\t"
        "adda.l %[dstStep],%[d]\n\t"
        "dbra %[n],1b"
        : [mask] "+a" (mask), [bits] "+a" (bits), [d] "+a" (d),
          [n] "+d" (n), [m] "=&d" (m), [s] "=&d" (s)
        : [wide] "d" (wide), [shift] "d" (shift), [srcStep] "r" (srcStep),
          [dstStep] "r" (dstStep)
        : "cc", "memory");
}
#endif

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
    dstSkip = (short)(dstRowBytes - n);
    srcSkip = (short)(srcRowBytes - n);
    dst += first;
    src += first;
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

int Dirty_NextRun(const unsigned char *row, short cols, short *pos,
                  short *start, short *len)
{
    short c = *pos;

    while (c < cols && !row[c]) c++;
    if (c >= cols) {
        *pos = c;
        return 0;
    }
    *start = c;
    while (c < cols && row[c]) c++;
    *len = (short)(c - *start);
    *pos = c;
    return 1;
}

/* Whether row has exactly the run [start, end): set, and clear either side. */
static int SameRun(const unsigned char *row, short cols, short start,
                   short end)
{
    short c;

    if ((start > 0 && row[start - 1]) || (end < cols && row[end])) return 0;
    for (c = start; c < end; c++) {
        if (!row[c]) return 0;
    }
    return 1;
}

int Dirty_TakeBlock(unsigned char *cells, short stride, short rows,
                    short cols, DirtyBlock *b)
{
    unsigned char *row = cells + (long)b->row * stride;
    short pos, end;

    for (; b->row < rows; b->row++, row += stride) {
        pos = 0;
        if (!Dirty_NextRun(row, cols, &pos, &b->col, &b->width)) continue;
        end = (short)(b->col + b->width);
        b->height = 0;
        do {
            memset(row + b->col, 0, (size_t)b->width);
            b->height++;
            row += stride;
        } while (b->row + b->height < rows
                 && SameRun(row, cols, b->col, end));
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

void Hud_Layout(short tile, short rows, short *headerH, short *slotH)
{
    short total = (short)(tile * rows);
    short head = (short)((tile * 11) / 4);     /* three lines of text */

    *slotH = (short)((total - head) / 4);
    *headerH = (short)(total - *slotH * 4);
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
