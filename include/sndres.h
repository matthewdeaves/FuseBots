/*
 * sndres.h -- Find the sampled sound inside a 'snd ' resource. Pure (no
 * Toolbox), host tested (tests/test_blit1.c).
 */
#ifndef SNDRES_H
#define SNDRES_H

/* Byte offset of the standard SoundHeader, or -1 if the resource is not a
 * format 1 or 2 'snd ' holding 8-bit mono sampled sound that fits in size.
 * *ticks receives the playing time in 1/60 s (at least 1). */
long SndRes_Header(const unsigned char *data, long size, long *ticks);

#endif /* SNDRES_H */
