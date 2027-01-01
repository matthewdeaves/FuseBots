/* Host tests for the 8-bit masked copy, against one pixel at a time. */
#include "blit8.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SRC_W 96
#define SRC_H 60
#define DST_W 80
#define DST_H 64
#define ROUNDS 20000

static unsigned char gPix[SRC_H * SRC_W], gMask[SRC_H * SRC_W / 8];
static unsigned char gGot[DST_H * DST_W], gWant[DST_H * DST_W];

static void Slow(unsigned char *dst, const Blit8Src *s, int w, int h)
{
    int x, y;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int sx = s->x + x, sy = s->y + y;
            int on = (gMask[sy * (SRC_W / 8) + sx / 8] >> (7 - sx % 8)) & 1;
            if (s->faint && ((sx + sy) & 1)) on = 0;
            if (on) dst[y * DST_W + x] = gPix[sy * SRC_W + sx];
        }
    }
}

/* Few values, so that clear ones stand alone, in pairs and in whole fours. */
static long Keyed(void)
{
    long i, fails = 0;
    size_t k;

    for (i = 0; i < ROUNDS; i++) {
        int w = rand() % 49, h = rand() % 49, x, y;
        int at = rand() % (DST_H - 48) * DST_W + rand() % (DST_W - 48);
        int from = rand() % (SRC_H - 48) * SRC_W + rand() % (SRC_W - 48);
        int kinds = 1 + rand() % 5;
        unsigned char clear = (unsigned char)(rand() % 3 * 0x7F);

        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                gPix[from + y * SRC_W + x] = (unsigned char)(clear + rand() % kinds);
        for (k = 0; k < sizeof(gGot); k++)
            gGot[k] = gWant[k] = (unsigned char)rand();
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                if (gPix[from + y * SRC_W + x] != clear)
                    gWant[at + y * DST_W + x] = gPix[from + y * SRC_W + x];
        Blit8_Keyed(gGot + at, DST_W, gPix + from, SRC_W, (short)w, (short)h,
                    clear);
        if (memcmp(gGot, gWant, sizeof(gGot)) != 0) fails++;
    }
    return fails;
}

int main(void)
{
    long i, fails;
    size_t k;

    srand(7);
    fails = Keyed();
    for (i = 0; i < ROUNDS; i++) {
        Blit8Src s;
        int w = rand() % 49, h = rand() % 49;
        int dx = rand() % (DST_W - 48), dy = rand() % (DST_H - 48);
        int solid = rand() % 3;

        if (i % 50 == 0) {
            for (k = 0; k < sizeof(gPix); k++) gPix[k] = (unsigned char)rand();
            for (k = 0; k < sizeof(gMask); k++) {
                gMask[k] = (unsigned char)(solid == 0 ? 0xFF : solid == 1
                               ? rand() : (rand() & 1 ? 0xF0 : 0x0F));
            }
        }
        for (k = 0; k < sizeof(gGot); k++)
            gGot[k] = gWant[k] = (unsigned char)rand();
        s.pixels = gPix;
        s.mask = gMask;
        s.rowBytes = SRC_W;
        s.maskRowBytes = SRC_W / 8;
        s.x = (short)(rand() % (SRC_W - 48));
        s.y = (short)(rand() % (SRC_H - 48));
        s.faint = (short)(rand() & 1);
        Slow(gWant + dy * DST_W + dx, &s, w, h);
        Blit8_Masked(gGot + dy * DST_W + dx, DST_W, &s, (short)w, (short)h);
        if (memcmp(gGot, gWant, sizeof(gGot)) != 0) fails++;
    }
    printf("test_blit8: %d checks, %ld failures\n", 2 * ROUNDS, fails);
    return fails ? 1 : 0;
}
