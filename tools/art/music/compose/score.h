/* score.h -- A game's instruments and tunes as they are read from text. The
 * format is described at the end of CONTRACT.md. */
#ifndef SCORE_H
#define SCORE_H
#include "../studio/studio.h"
#include "net.h"

#define MOST_HARMONICS STUDIO_HARMONICS
#define MOST_INSTRUMENTS STUDIO_INSTRUMENTS
#define MOST_DRUMS 16
#define MOST_PARTS 8
#define MOST_SECTIONS 24
#define MOST_ORDER 64
#define MOST_NOTES 1200
#define MOST_MIXES 160
#define MOST_WALK 128
#define MOST_FIGURES 8
#define TICKS_A_SEC STUDIO_TICKS

typedef StudioInstrument Instrument;
typedef StudioDrum Drum;
typedef StudioFigure Figure;

enum { TOUCH_FULL = STUDIO_FULL, TOUCH_SOFT = STUDIO_SOFT, TOUCH_BRIEF = STUDIO_BRIEF };
enum { FREE_NOT, FREE_PASSING, FREE_LEANING };      /* ~ on its way; > leans on the beat, then resolves */

typedef struct {
    int pitch;                              /* MIDI; -1 a rest; or the drum */
    int steps, touch;                       /* TOUCH_ */
    int free;                               /* foreign to its triad: FREE_ */
} Note;

typedef struct {
    char name[24];
    Note *note[MOST_PARTS];
    int notes[MOST_PARTS], steps;
    Triad walk[MOST_WALK];                  /* its harmony; none: not planned */
    int triads;
} Section;

typedef struct {
    char name[24];
    int instrument;                         /* -1: the drums */
    double off;                             /* levels taken off */
    int modern_only;
    int layer;                              /* 0: always there */
} Part;

typedef struct {
    char title[64], file[64];
    char feeling[256];                       /* meant: happy sad peaceful scary: why */
    int se;                                 /* the small speaker's own */
    int even, odd;                          /* ticks a step */
    int bar, loops, sample;
    char under[96];                         /* effects it must never cover, by name */
    int gives_way;                          /* the part a figure replaces; -1 */
    int enter, entered;                     /* the preview: bars from layer to layer,
                                             * and how many are there at once */
    double ring;                            /* modern: seconds after the last note */
    int seams;                              /* ticks one take may run into the next, on another machine */
    int takes;                              /* places in the order to begin at */
    double heard;                           /* seconds at a time, in the game */
    double loud;                            /* dB(A), the modern version */
    Part part[MOST_PARTS];
    int parts;
    Section section[MOST_SECTIONS];
    int sections;
    int order[MOST_ORDER], orders;
} Score;

/* How loud a piece and its parts are: all of it in band.txt, in one place. */
typedef struct {
    char piece[24], part[MOST_PARTS][24];   /* NAME, or NAME.se */
    double loud, level[MOST_PARTS];
    int parts;
} Mix;

typedef struct {
    Instrument instrument[MOST_INSTRUMENTS];
    Figure figure[MOST_FIGURES];
    int figures;
    Drum drum[MOST_DRUMS];
    Mix mix[MOST_MIXES];
    int instruments, drums, mixes;
    double room, damp;                      /* how long it rings, how dull */
} Band;

void Fail(const char *why, ...);
void Band_Read(Band *b, const char *path);
/* `name` is its line in the band's table. */
void Score_Read(Score *s, const Band *b, const char *path, const char *name);
int Score_Ticks(const Score *s);            /* from its start to its end */
int Section_Ticks(const Score *s, int section);
double Note_Hz(int midi);
/* The triad at a step, or 0. */
const Triad *Section_Triad(const Section *sec, int step);

#endif
