/*
 * shelf.h -- A game's finished music, between three threads that never wait for
 * each other: the game says what it wants, a worker makes it, the mixer takes
 * what is there. What is not ready is silent. Needs C11's atomics.
 *
 *   the game's thread    Shelf_Want when the state changes
 *   the worker           while (!quit) if (!Shelf_Work(&shelf)) sleep 50 ms
 *   the mixer            Shelf_Take, copy, Shelf_Give, in one callback
 *
 * To end: Shelf_Stop, join the worker, close the audio device, Shelf_Close.
 */
#ifndef SHELF_H
#define SHELF_H
#include <stdatomic.h>
#include "studio.h"

#define SHELF_PIECES 64         /* more do not build: gk_music() */

typedef struct {
    atomic_int want;                    /* 0: not; the highest is made first */
    atomic_int state;                   /* empty, failed, or ready + readers */
    short *layer[STUDIO_LAYERS];
    long samples;
} ShelfPiece;

typedef struct {
    const StudioPiece *piece;
    int pieces, rate;
    Studio *studio;                     /* the worker's */
    atomic_int stop;
    ShelfPiece on[SHELF_PIECES];
} Shelf;

int Shelf_Open(Shelf *s, const StudioBand *band, const StudioPiece *piece, int pieces, int rate);
/* 0 drops it, once the mixer has let go of it. */
void Shelf_Want(Shelf *s, int piece, int urgency);
/* Makes or drops one piece. 0: there is nothing to do now. */
int Shelf_Work(Shelf *s);
/* All layers begin together and are `*samples` long. 0: not ready, or no such
 * layer: silence. After anything but 0, Shelf_Give, before the callback ends. */
const short *Shelf_Take(Shelf *s, int piece, int layer, long *samples);
void Shelf_Give(Shelf *s, int piece);
int Shelf_Ready(const Shelf *s, int piece);
void Shelf_Stop(Shelf *s);
void Shelf_Close(Shelf *s);

#endif
