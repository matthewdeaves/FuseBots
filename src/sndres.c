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

long SndRes_Header(const unsigned char *data, long size, long *ticks)
{
    long pos;
    long count;
    unsigned long cmd, offset, length, rate;

    if (data == 0 || size < 6) return -1;

    if (Get16(data) == 1) {
        pos = 4 + (long)Get16(data + 2) * 6;    /* skip the synth list */
    } else if (Get16(data) == 2) {
        pos = 4;                                /* skip the ref count */
    } else {
        return -1;
    }

    if (pos + 2 > size) return -1;
    count = (long)Get16(data + pos);
    pos += 2;

    for (; count > 0 && pos + 8 <= size; count--, pos += 8) {
        cmd = Get16(data + pos);
        if (cmd != (CMD_DATA_OFFSET | CMD_SOUND)
            && cmd != (CMD_DATA_OFFSET | CMD_BUFFER)) continue;

        offset = Get32(data + pos + 4);
        if (offset > (unsigned long)size
            || (unsigned long)size - offset < HEADER_BYTES) return -1;
        if (data[offset + 20] != 0) return -1;  /* stdSH only */
        length = Get32(data + offset + 4);
        rate = Get32(data + offset + 8) >> 16;  /* Fixed: whole Hz */
        if (rate == 0 || length == 0 || length > 4000000UL
            || length > (unsigned long)size - offset - HEADER_BYTES) return -1;
        *ticks = (long)((length * 60UL) / rate) + 1;
        return (long)offset;
    }
    return -1;
}
