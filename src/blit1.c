/*
 * blit1.c -- see blit1.h. Word access only, so it is safe on a 68000
 * (even addresses) and behaves the same on a little-endian test host.
 */
#include "blit1.h"
#include <stddef.h>

void Blit1_Cell(const Blit1Surf *dst, short x, short y,
                const unsigned short *src, const unsigned short *mask,
                short srcRowWords, short h)
{
    unsigned short *d;
    unsigned short s, m;
    short word, shift;
    int left, right;

    if (y < 0) {
        h = (short)(h + y);
        src -= (long)y * srcRowWords;
        if (mask != NULL) mask -= (long)y * srcRowWords;
        y = 0;
    }
    if (y + h > dst->height) h = (short)(dst->height - y);
    if (h <= 0 || x <= -16) return;

    /* floor(x / 16) without relying on signed shifts */
    word = (short)((x + 16) / 16 - 1);
    shift = (short)(x - word * 16);
    left = (word >= 0 && word < dst->clipWords);
    right = (shift != 0 && word + 1 >= 0 && word + 1 < dst->clipWords);
    if (!left && !right) return;

    d = dst->base + (long)y * dst->rowWords + word;

    for (; h > 0; h--) {
        s = *src;
        m = (unsigned short)0xFFFF;
        if (mask != NULL) {
            m = *mask;
            s &= m;
            mask += srcRowWords;
        }
        src += srcRowWords;
        if (m != 0) {
            if (shift == 0) {
                d[0] = (unsigned short)((d[0] & ~m) | s);
            } else {
                if (left) {
                    d[0] = (unsigned short)((d[0] & ~(m >> shift))
                                            | (s >> shift));
                }
                if (right) {
                    d[1] = (unsigned short)((d[1] & ~(m << (16 - shift)))
                                            | (s << (16 - shift)));
                }
            }
        }
        d += dst->rowWords;
    }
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
