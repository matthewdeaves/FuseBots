/*
 * blit8.h -- Masked copy between 8-bit pictures that share a colour table:
 * the colour classic Macs' sprites. No Toolbox, host tested
 * (tests/test_blit8.c).
 */
#ifndef BLIT8_H
#define BLIT8_H

/* Where to read: pixels a byte each, and a 1-bit mask of the same shape
 * (bit 7 is the leftmost pixel, 1 is opaque). */
typedef struct {
    const unsigned char *pixels;
    const unsigned char *mask;
    long  rowBytes;
    long  maskRowBytes;
    short x, y;         /* the first pixel to copy */
    short faint;        /* only every other pixel, a chequer from 0, 0 */
} Blit8Src;

/* Copy w x h pixels to dst (its first pixel, rows dstRowBytes apart) where
 * the mask is set. The caller clips. */
void Blit8_Masked(unsigned char *dst, long dstRowBytes, const Blit8Src *src,
                  short w, short h);

/* Copy w x h pixels, rows srcRowBytes apart, all but those of the value clear.
 * For pieces of a menu, which have no mask. The caller clips. */
void Blit8_Keyed(unsigned char *dst, long dstRowBytes,
                 const unsigned char *src, long srcRowBytes,
                 short w, short h, unsigned char clear);

#endif /* BLIT8_H */
