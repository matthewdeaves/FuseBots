/*
 * blit1.c -- see blit1.h. Word access only, so it is safe on a 68000
 * (even addresses) and behaves the same on a little-endian test host.
 */
#include "blit1.h"
#include <stddef.h>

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

void Blit1_Cell(const Blit1Surf *dst, short x, short y, const Blit1Src *src)
{
    Blit1Src cell = *src;
    const unsigned short *bits, *mask;
    short srcRowWords, w, h;
    unsigned short *d;
    unsigned long wide, s, m;
    unsigned short m0, m1, m2;
    short word, shift;
    int cols, use0, use1, use2;

    if (!ClipToSurf(dst, x, &y, &cell)) return;
    bits = cell.bits;
    mask = cell.mask;
    w = cell.w;
    h = cell.h;
    srcRowWords = cell.rowWords;

    /* the w leftmost bits of the cell */
    wide = w >= 32 ? 0xFFFFFFFFUL
                   : (0xFFFFFFFFUL << (32 - w)) & 0xFFFFFFFFUL;
    /* floor(x / 16) without relying on signed shifts; x > -32 here */
    word = (short)((x + 32) / 16 - 2);
    shift = (short)(x - word * 16);
    cols = WordsOnSurf(word, dst->rowWords);
    use0 = cols & 1;
    use1 = cols & 2;
    use2 = cols & 4;

    d = dst->base + (long)y * dst->rowWords + word;

    for (; h > 0; h--) {
        s = (unsigned long)bits[0] << 16;
        if (w > 16) s |= bits[1];
        bits += srcRowWords;
        m = wide;
        if (mask != NULL) {
            unsigned long opaque = (unsigned long)mask[0] << 16;
            if (w > 16) opaque |= mask[1];
            m &= opaque;
            mask += srcRowWords;
        }
        if (m != 0) {
            s &= m;
            m0 = (unsigned short)(m >> (16 + shift));
            m1 = (unsigned short)(m >> shift);
            m2 = (unsigned short)(m << (16 - shift));
            if (use0 && m0 != 0) {
                d[0] = (unsigned short)((d[0] & ~m0) | (s >> (16 + shift)));
            }
            if (use1 && m1 != 0) {
                d[1] = (unsigned short)((d[1] & ~m1)
                                        | (unsigned short)(s >> shift));
            }
            if (use2 && m2 != 0) {
                d[2] = (unsigned short)((d[2] & ~m2)
                                        | (unsigned short)(s << (16 - shift)));
            }
        }
        d += dst->rowWords;
    }
}

void Copy_Rect(unsigned char *dst, const unsigned char *src, short rowBytes,
               short first, short end, short rows)
{
    short n = (short)(end - first);
    short odd, pair, rest, fours, ones, tail, k, skip;
    unsigned int *d;
    const unsigned int *s;

    if (n <= 0 || rows <= 0) return;
    /* a byte to get even, a word to get to a long boundary */
    odd = (short)(first & 1);
    rest = (short)(n - odd);
    pair = (short)((((first + odd) & 2) && rest >= 2) ? 2 : 0);
    rest = (short)(rest - pair);
    tail = (short)(rest & 3);
    fours = (short)(rest >> 4);
    ones = (short)((rest >> 2) & 3);
    skip = (short)(rowBytes - n);
    dst += first;
    src += first;
    for (; rows > 0; rows--) {
        if (odd) *dst++ = *src++;
        if (pair) {
            *(unsigned short *)dst = *(const unsigned short *)src;
            dst += 2;
            src += 2;
        }
        d = (unsigned int *)dst;
        s = (const unsigned int *)src;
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
        dst += skip;
        src += skip;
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
