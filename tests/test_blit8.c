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

int main(void)
{
    long i, fails = 0;
    size_t k;

    srand(7);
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
    printf("test_blit8: %d checks, %ld failures\n", ROUNDS, fails);
    return fails ? 1 : 0;
}
