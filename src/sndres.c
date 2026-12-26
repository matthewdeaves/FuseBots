/*
 * sndres.c -- see sndres.h. Inside Macintosh: Sound, 'snd ' resource format.
 */
#include "sndres.h"

#define CMD_SOUND       80
#define CMD_BUFFER      81
#define CMD_DATA_OFFSET 0x8000
#define HEADER_BYTES    22

static unsigned long Get16(const unsigned char *p)
{
    return ((unsigned long)p[0] << 8) | p[1];
}

static unsigned long Get32(const unsigned char *p)
{
    return (Get16(p) << 16) | Get16(p + 2);
}

/* Where the command count sits in a format 1 or 2 resource, or -1. */
static long CommandList(const unsigned char *data, long size)
{
    long pos;

    if (data == 0 || size < 6) return -1;
    if (Get16(data) == 1) {
        pos = 4 + (long)Get16(data + 2) * 6;    /* skip the synth list */
    } else if (Get16(data) == 2) {
        pos = 4;                                /* skip the ref count */
    } else {
        return -1;
    }
    return pos + 2 > size ? -1 : pos;
}

/* The standard sampled header at offset: its offset if it is sound, or -1. */
static long CheckHeader(const unsigned char *data, long size,
                        unsigned long offset, long *ticks)
{
    unsigned long length, rate;

    if (offset > (unsigned long)size
        || (unsigned long)size - offset < HEADER_BYTES) return -1;
    if (data[offset + 20] != 0) return -1;      /* stdSH only */
    length = Get32(data + offset + 4);
    rate = Get32(data + offset + 8) >> 16;      /* Fixed: whole Hz */
    if (rate == 0 || length == 0 || length > 4000000UL
        || length > (unsigned long)size - offset - HEADER_BYTES) return -1;
    *ticks = (long)((length * 60UL) / rate) + 1;
    return (long)offset;
}

long SndRes_Header(const unsigned char *data, long size, long *ticks)
{
    long pos = CommandList(data, size);
    long count;
    unsigned long cmd;

    if (pos < 0) return -1;
    count = (long)Get16(data + pos);
    for (pos += 2; count > 0 && pos + 8 <= size; count--, pos += 8) {
        cmd = Get16(data + pos);
        if (cmd == (CMD_DATA_OFFSET | CMD_SOUND)
            || cmd == (CMD_DATA_OFFSET | CMD_BUFFER)) {
            return CheckHeader(data, size, Get32(data + pos + 4), ticks);
        }
    }
    return -1;
}

long SndRes_Ticks(long length, unsigned long step)
{
    unsigned long frac = 0;
    long pos = 0, n = 0;

    while (pos < length) {
        frac += step;
        pos += (long)(frac >> 16);
        frac &= 0xFFFF;
        n++;
    }
    return (n + SND_TICK_SAMPLES - 1) / SND_TICK_SAMPLES;
}

void SndRes_Stretch(unsigned char *out, long ticks, const unsigned char *in,
                    long length, unsigned long step)
{
    unsigned long frac = 0;
    long pos = 0, n;

    for (n = ticks * SND_TICK_SAMPLES; n > 0; n--) {
        *out++ = (unsigned char)(pos < length ? in[pos] : 0);
        frac += step;
        pos += (long)(frac >> 16);
        frac &= 0xFFFF;
    }
}

/* Runs at interrupt level every tick a sound plays, so no loop: movep puts
 * four bytes into every other one in 24 cycles. */
/* cppcheck-suppress constParameterPointer; the assembler writes there */
void SndRes_Tick(unsigned char *words, const unsigned char *in)
{
#if defined(__GNUC__) && defined(__mc68000__)
    long four;

/* n longs of samples from byte offset `at` on */
#define LONGS(at, n) \
        ".set sndAt," #at "\n\t" ".rept " #n "\n\t" \
        "move.l (%1)+,%2\n\t" "movep.l %2,sndAt(%0)\n\t" \
        ".set sndAt,sndAt+8\n\t" ".endr\n\t"
    __asm__ volatile (
        LONGS(24, 89)
        "move.b (%1)+,736(%0)\n\t"
        "move.b (%1)+,738(%0)\n\t"
        LONGS(0, 3)
        : "+a" (words), "+a" (in), "=&d" (four)
        : : "cc", "memory");
#undef LONGS
#else
    short n;

    for (n = SND_LEAD; n < SND_TICK_SAMPLES; n++) words[2 * n] = *in++;
    for (n = 0; n < SND_LEAD; n++) words[2 * n] = *in++;
#endif
}
