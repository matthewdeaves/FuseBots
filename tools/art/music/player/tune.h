/*
 * tune.h -- Plays a tune by adding up a few short waves, one tick (1/60.15 s)
 * at a time. Pure C, no Toolbox, no allocation; it may run at interrupt level.
 *
 * A game has one bank for each kind of Mac (instruments and drums) and any
 * number of tunes, about 1 KB each. Both are made by compose/. That program
 * also plays every tune through this very code from end to end and refuses one
 * whose voices together pass 8 bits: that is why nothing is clipped here.
 */
#ifndef TUNE_H
#define TUNE_H

#define TUNE_VOICES    8
#define TUNE_LEVELS    16       /* 2 dB apart; the highest is full */
#define TUNE_WAVE      256
#define TUNE_INSTR     12
#define TUNE_SLOW      185      /* samples a tick at 11127 Hz */
#define TUNE_FAST      370      /* at 22255 Hz */

typedef struct {
    const signed char *scaled;  /* every wave at every level */
    const unsigned char *instr, *drum;
    const signed char *hits;    /* the samples of the drums */
    const unsigned char *figure;
    short figures;
    short samples;              /* a tick: TUNE_SLOW or TUNE_FAST */
} TuneBank;

typedef struct {
    const unsigned char *at;    /* the next event */
    const unsigned char *instr;
    const signed char *wave;    /* 16 levels of 256 */
    const signed char *hit;     /* a drum's samples yet to come */
    unsigned long step, phase;  /* 8.16: which of the 256, and between */
    short left;                 /* ticks of this note */
    short hits;
    short level;                /* 8.8, 15 << 8 is full */
    short soft;                 /* what is taken off, in whole levels */
    short age;
    short gate;                 /* ticks before its end when it is let go */
    unsigned char on, held, drums, odd;
    unsigned char layer;        /* its bit */
} TuneVoice;

typedef struct {
    const TuneBank *bank;
    const unsigned char *data;  /* 0: nothing plays */
    TuneVoice voice[TUNE_VOICES];
    TuneVoice figure;           /* what an event plays, over everything */
    short voices, section, sections;
    short left;                 /* ticks of this section */
    const unsigned char *chord; /* the harmony now, and the ticks it has left */
    short chordLeft;
    short bar;                  /* ticks to the end of the bar */
    short rest;                 /* ticks of silence still to come */
    unsigned char layers, heard;    /* asked for; and until the bar ends */
    short fade, faded;          /* 8.8 a tick, and so far */
    unsigned char mute;         /* one bit a voice: for the tests */
} Tune;

/* How much memory Tune_Bank wants for a bank, 0 if this is not one. */
long Tune_BankSize(const unsigned char *data, long size);
/* Both pieces of memory must stay. About 80 ms a wave on a Mac SE: once. */
void Tune_Bank(TuneBank *b, const unsigned char *data, void *memory);

/* 0 if the tune is not one for this bank. */
int Tune_Start(Tune *t, const TuneBank *b, const unsigned char *tune, long size);
/* Straight after the start: begin at another place, so that not every round
 * sounds like the last. Any number from 0 up; it wraps. */
void Tune_Take(Tune *t, short take);

/* A piece can have layers: 0 is always heard, 1 to 4 when their bit is set here.
 * They come and go where a bar ends; straight after the start, at once. */
void Tune_Layers(Tune *t, unsigned char bits);
/* Straight after the start or later: only the first so many voices of the piece
 * from now on, until it is started again. What sounds of the others ends as a note
 * does. The composer puts the voices in this order: what must be heard first. */
void Tune_Voices(Tune *t, short most);
/* Silence for so many ticks; the tune goes on underneath. */
void Tune_Break(Tune *t, short ticks);
/* A few quick notes for an event, in the harmony that sounds now. They take the
 * place of one voice. 0: this tune or bank has none; use a sample. */
int Tune_Figure(Tune *t, short figure);
int Tune_Has(const Tune *t, short figure);      /* only the question */
void Tune_Fade(Tune *t, short ticks);   /* silent after so many, then over */
/* The next tick: bank->samples bytes, 128 is silence. 0 when it is over; the
 * bytes are silence then. A tune that loops is never over by itself. With out
 * 0 its time goes on unheard, for a tenth of the work. */
int Tune_Tick(Tune *t, unsigned char *out);

#endif
