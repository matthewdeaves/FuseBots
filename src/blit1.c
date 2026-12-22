/*
 * blit1.c -- see blit1.h. Word access only, so it is safe on a 68000
 * (even addresses) and behaves the same on a little-endian test host.
 */
#include "blit1.h"
#include <stddef.h>

void Blit1_Cell(const Blit1Surf *dst, short x, short y,
                const unsigned short *src, const unsigned short *mask,
                short srcRowWords, short w, short h)
{
    unsigned short *d;
    unsigned long wide, s, m;
    unsigned short m0, m1, m2;
    short word, shift;
    int use0, use1, use2;

    if (y < 0) {
        h = (short)(h + y);
        src -= (long)y * srcRowWords;
        if (mask != NULL) mask -= (long)y * srcRowWords;
        y = 0;
    }
    if (y + h > dst->height) h = (short)(dst->height - y);
    if (x + w > dst->width) w = (short)(dst->width - x);
    if (h <= 0 || w <= 0 || x + w <= 0) return;

    /* the w leftmost bits of the cell */
    wide = w >= 32 ? 0xFFFFFFFFUL
                   : (0xFFFFFFFFUL << (32 - w)) & 0xFFFFFFFFUL;
    /* floor(x / 16) without relying on signed shifts; x > -32 here */
    word = (short)((x + 32) / 16 - 2);
    shift = (short)(x - word * 16);
    use0 = (word >= 0 && word < dst->rowWords);
    use1 = (word + 1 >= 0 && word + 1 < dst->rowWords);
    use2 = (word + 2 >= 0 && word + 2 < dst->rowWords);

    d = dst->base + (long)y * dst->rowWords + word;

    for (; h > 0; h--) {
        s = (unsigned long)src[0] << 16;
        if (w > 16) s |= src[1];
        src += srcRowWords;
        m = wide;
        if (mask != NULL) {
            unsigned long bits = (unsigned long)mask[0] << 16;
            if (w > 16) bits |= mask[1];
            m &= bits;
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

void Copy_Bytes(unsigned char *dst, const unsigned char *src, short first,
                short end)
{
    unsigned short *d;
    const unsigned short *s;
    short n;

    if (end <= first) return;
    if (first & 1) {
        dst[first] = src[first];
        first++;
    }
    d = (unsigned short *)(dst + first);
    s = (const unsigned short *)(src + first);
    for (n = (short)((end - first) >> 1); n > 0; n--) *d++ = *s++;
    if ((end - first) & 1) dst[end - 1] = src[end - 1];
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

int Clip_Cell(short *dx, short *dy, short *sx, short *sy,
              short *w, short *h, short boundW, short boundH)
{
    if (*dx < 0) {
        *sx = (short)(*sx - *dx);
        *w = (short)(*w + *dx);
        *dx = 0;
    }
    if (*dy < 0) {
        *sy = (short)(*sy - *dy);
        *h = (short)(*h + *dy);
        *dy = 0;
    }
    if (*dx + *w > boundW) *w = (short)(boundW - *dx);
    if (*dy + *h > boundH) *h = (short)(boundH - *dy);
    return *w > 0 && *h > 0;
}

void Hud_Layout(short tile, short rows, short *headerH, short *slotH)
{
    short total = (short)(tile * rows);
    short head = (short)(tile + (tile * 3) / 4);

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
