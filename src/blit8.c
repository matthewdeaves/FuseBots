/*
 * blit8.c -- see blit8.h. Four pixels at a time: a nibble of the mask picks
 * a long of 0x00 and 0xFF bytes. Sprites land on any pixel; the machines
 * with a colour screen (68020 and up, PowerPC) read and write longs at any
 * address, others go through memcpy.
 */
#include "blit8.h"
#include <string.h>

typedef unsigned int Four;      /* four pixels */
typedef char FourIsFourBytes[sizeof(Four) == 4 ? 1 : -1];

#if defined(__m68k__) || defined(__ppc__) || defined(__POWERPC__)
#define LOAD4(p)     (*(const Four *)(const void *)(p))
#define STORE4(p, v) (*(Four *)(void *)(p) = (v))
#else
static Four Load4(const unsigned char *p)
{
    Four v;
    memcpy(&v, p, 4);
    return v;
}
#define LOAD4(p)     Load4(p)
#define STORE4(p, v) do { Four v_ = (v); memcpy((p), &v_, 4); } while (0)
#endif

static Four gSpread[16];        /* mask nibble -> bytes, in memory order */
static int gSpreadReady = 0;

static void MakeSpread(void)
{
    unsigned char b[4];
    int n, i;

    for (n = 0; n < 16; n++) {
        for (i = 0; i < 4; i++) b[i] = (unsigned char)((n & (8 >> i)) ? 0xFF : 0);
        memcpy(&gSpread[n], b, 4);
    }
    gSpreadReady = 1;
}

/* Pixels one by one: what does not fill a whole nibble of the mask. */
static void Singles(unsigned char *dst, const unsigned char *src,
                    const unsigned char *mask, short x, short n,
                    unsigned char keep)
{
    for (; n > 0; n--, x++, dst++) {
        if (mask[x >> 3] & keep & (0x80 >> (x & 7))) *dst = src[x];
    }
}

/* n fours from pixel x, a multiple of 4. */
static void Fours(unsigned char *dst, const unsigned char *src,
                  const unsigned char *mask, short x, short n,
                  unsigned char keep)
{
    int low = (x & 4) != 0;

    src += x;
    mask += x >> 3;
    for (; n > 0; n--, dst += 4, src += 4) {
        unsigned int m = *mask & (unsigned int)keep;

        if (low) {
            m &= 15;
            mask++;
        } else {
            m >>= 4;
        }
        low = !low;
        if (m == 15) {
            STORE4(dst, LOAD4(src));
        } else if (m != 0) {
            Four on = gSpread[m];
            STORE4(dst, (LOAD4(dst) & ~on) | (LOAD4(src) & on));
        }
    }
}

void Blit8_Masked(unsigned char *dst, long dstRowBytes, const Blit8Src *src,
                  short w, short h)
{
    const unsigned char *pixels = src->pixels + src->y * src->rowBytes;
    const unsigned char *mask = src->mask + src->y * src->maskRowBytes;
    short lead = (short)(-src->x & 3);
    short fours, tail, r;

    if (w <= 0) return;
    if (!gSpreadReady) MakeSpread();
    if (lead > w) lead = w;
    fours = (short)((w - lead) >> 2);
    tail = (short)((w - lead) & 3);
    for (r = 0; r < h; r++) {
        unsigned char keep = 0xFF;

        if (src->faint) keep = (unsigned char)(((src->y + r) & 1) ? 0x55 : 0xAA);
        if (lead) Singles(dst, pixels, mask, src->x, lead, keep);
        Fours(dst + lead, pixels, mask, (short)(src->x + lead), fours, keep);
        if (tail) {
            Singles(dst + w - tail, pixels, mask, (short)(src->x + w - tail),
                    tail, keep);
        }
        dst += dstRowBytes;
        pixels += src->rowBytes;
        mask += src->maskRowBytes;
    }
}

static void KeyedRow(unsigned char *dst, const unsigned char *src, short w,
                     unsigned char clear, Four clear4)
{
    short n;

    for (; w >= 4; w = (short)(w - 4), dst += 4, src += 4) {
        Four v = LOAD4(src), x = v ^ clear4;

        /* no byte of x is 0: nothing here is clear */
        if (((x - 0x01010101U) & ~x & 0x80808080U) == 0) {
            STORE4(dst, v);
        } else if (x != 0) {
            for (n = 0; n < 4; n++) if (src[n] != clear) dst[n] = src[n];
        }
    }
    for (n = 0; n < w; n++) if (src[n] != clear) dst[n] = src[n];
}

void Blit8_Keyed(unsigned char *dst, long dstRowBytes,
                 const unsigned char *src, long srcRowBytes,
                 short w, short h, unsigned char clear)
{
    Four clear4 = clear * 0x01010101U;

    for (; h > 0; h--, dst += dstRowBytes, src += srcRowBytes)
        KeyedRow(dst, src, w, clear, clear4);
}
