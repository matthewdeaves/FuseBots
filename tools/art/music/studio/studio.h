/*
 * studio.h -- Makes a game's music on a modern computer from its notes: no sound
 * files are shipped. compose writes the notes, instruments and levels as C
 * (music.c); this turns a piece into samples, 100 to 1000 times as fast as it
 * plays. No files, no threads, no global state: one Studio a thread.
 */
#ifndef STUDIO_H
#define STUDIO_H

#define STUDIO_HARMONICS   40
#define STUDIO_INSTRUMENTS 12
#define STUDIO_LAYERS      7
#define STUDIO_TICKS       (22254.5454545 / 370)        /* a second */

typedef struct {
    char name[24];
    double harmonic[STUDIO_HARMONICS + 1];
    int harmonics;
    double attack, fall, hold, release;     /* in levels of 2 dB, and ticks */
    int gate, delay;
    double vibrato;                         /* cents */
    double detune, room, bright;            /* only the modern version's */
} StudioInstrument;

typedef struct {
    char name[24];
    double from, to, bend;                  /* Hz, Hz, seconds to get there */
    double tone, noise;                     /* loudness, 0 to 1 */
    double length, dull, room;              /* seconds, 0 to 1 */
} StudioDrum;

/* A few notes for an event, counted from the root of the triad that sounds. */
typedef struct {
    char name[24];
    int instrument, off, notes;
    int degree[7], octave[7], ticks[7];     /* degree 0 to 4: R T V Q S */
} StudioFigure;

typedef struct {
    const StudioInstrument *instrument;
    const StudioDrum *drum;
    const StudioFigure *figure;
    int instruments, drums, figures;
    double ring, damp;                      /* the room: how long, how dull */
} StudioBand;

/* How a note is touched: neither FULL nor SOFT is 2 dB under full, SOFT 6, both 10.
 * BRIEF: let go at half its length. */
enum { STUDIO_FULL = 1, STUDIO_SOFT = 2, STUDIO_BRIEF = 4 };

typedef struct {
    signed char pitch;                      /* MIDI; -1 a rest; or the drum */
    unsigned char touch;
    short steps;
} StudioNote;

typedef struct {
    unsigned char root, minor;              /* 0 is C */
    short steps;
} StudioTriad;

typedef struct {
    short steps, triads;
    const StudioTriad *triad;               /* 0: no harmony is planned */
    const StudioNote *const *note;          /* one list a part */
    const short *notes;
} StudioSection;

typedef struct {
    short instrument, layer;                /* -1: the drums; 0: always there */
    double off;                             /* levels taken off */
} StudioPart;

typedef struct {
    const char *name;
    short even, odd;                        /* ticks a step */
    short loops, parts, orders;
    const StudioPart *part;
    const StudioSection *section;
    const short *order;                     /* sections */
    double ring;                            /* seconds after the last note */
    double drive, gain;                     /* its measured loudness; compose */
} StudioPiece;

typedef struct Studio Studio;

/* 0 without memory. `stop` may be 0; it is asked at every note, and once it
 * answers other than 0 the piece is given up. */
Studio *Studio_Open(const StudioBand *band, int (*stop)(void *), void *about);
void Studio_Close(Studio *studio);

/* The parts whose layer has its bit in `layers`, 16 bits, one channel, levelled;
 * how many samples. 0 without memory or when stopped. free() them. All layers of
 * a piece are equally long: play them in step. */
long Studio_Make(Studio *studio, const StudioPiece *piece, int layers, int rate, short **out);
int Studio_Layers(const StudioPiece *piece);        /* those it has, as bits */

/* Figure n of the band in this harmony, about 9 dB over a tune. */
long Studio_MakeFigure(Studio *studio, int figure, const StudioTriad *triad, int rate, short **out);
/* The harmony at a sample of the piece, for the figure that belongs there. */
const StudioTriad *Studio_TriadAt(const StudioPiece *piece, long sample, int rate);

/* For compose, which has yet to measure: not levelled, 1 is a full wave. */
long Studio_Sum(Studio *studio, const StudioPiece *piece, int layers, double rate, float **out);
long Studio_DrumSamples(const StudioDrum *d, double rate, float **out);

#endif
