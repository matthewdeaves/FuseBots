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

/* The hardware of a Mac Plus or SE plays a buffer of this many samples every
 * tick, one in the high byte of each word. */
#define SND_TICK_SAMPLES 370

/* The samples of `ticks` whole ticks at the hardware's rate, picked from in
 * as the Sound Driver picks them: every 1/60 s it steps through them by the
 * Fixed step. After the last come zeros, as from the driver. SndRes_Ticks
 * says how many ticks there are. */
long SndRes_Ticks(long length, unsigned long step);
void SndRes_Stretch(unsigned char *out, long ticks, const unsigned char *in,
                    long length, unsigned long step);

/* Fills the hardware's buffer with the next tick's samples: words SND_LEAD
 * to the last first, and then words 0 on with the samples after those, which
 * are played at the start of the next tick. */
#define SND_LEAD    12
void SndRes_Tick(unsigned char *words, const unsigned char *in);

#endif /* SNDRES_H */
