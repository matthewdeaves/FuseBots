/* shelf.c -- see shelf.h. From the composer's repo, studio/ at 5fccf93. Only the
 * worker writes samples or frees them; it does so while `state` keeps everybody
 * else away. */
#include <stdlib.h>
#include <string.h>
#include "shelf.h"

enum { EMPTY, FAILED, READY };          /* READY + 1: one reader ... */

static int Stopped(void *about)
{
    return atomic_load(&((Shelf *)about)->stop);
}

int Shelf_Open(Shelf *s, const StudioBand *band, const StudioPiece *piece, int pieces, int rate)
{
    memset(s, 0, sizeof(*s));
    if (pieces > SHELF_PIECES) return 0;
    s->piece = piece;
    s->pieces = pieces;
    s->rate = rate;
    s->studio = Studio_Open(band, Stopped, s);
    return s->studio != 0;
}

void Shelf_Want(Shelf *s, int piece, int urgency)
{
    atomic_store(&s->on[piece].want, urgency);
}

static void Clear(ShelfPiece *p)
{
    int i;

    for (i = 0; i < STUDIO_LAYERS; i++) {
        free(p->layer[i]);
        p->layer[i] = 0;
    }
}

/* Nobody reads it and nobody wants it: 1 if it was dropped. */
static int Drop(ShelfPiece *p)
{
    int ready = READY;

    if (atomic_load(&p->want)) return 0;
    if (atomic_load(&p->state) == FAILED) atomic_store(&p->state, EMPTY);   /* may be tried again */
    if (!atomic_compare_exchange_strong(&p->state, &ready, EMPTY)) return 0;
    Clear(p);
    return 1;
}

static void Make(Shelf *s, int piece)
{
    ShelfPiece *p = &s->on[piece];
    const int layers = Studio_Layers(&s->piece[piece]);
    int i;

    for (i = 0; i < STUDIO_LAYERS; i++) {
        if (!(layers >> i & 1)) continue;
        p->samples = Studio_Make(s->studio, &s->piece[piece], 1 << i, s->rate, &p->layer[i]);
        if (p->samples) continue;
        p->layer[i] = 0;
        Clear(p);
        atomic_store(&p->state, FAILED);
        return;
    }
    atomic_store(&p->state, READY);
}

int Shelf_Work(Shelf *s)
{
    int i, best = -1, most = 0;

    if (Stopped(s)) return 0;
    for (i = 0; i < s->pieces; i++) if (Drop(&s->on[i])) return 1;
    for (i = 0; i < s->pieces; i++) {
        const int want = atomic_load(&s->on[i].want);

        if (want <= most || atomic_load(&s->on[i].state) != EMPTY) continue;
        most = want;
        best = i;
    }
    if (best < 0) return 0;
    Make(s, best);
    return 1;
}

const short *Shelf_Take(Shelf *s, int piece, int layer, long *samples)
{
    ShelfPiece *p = &s->on[piece];
    int now = atomic_load(&p->state);

    do {
        if (now < READY) return 0;
    } while (!atomic_compare_exchange_weak(&p->state, &now, now + 1));
    if (!p->layer[layer]) {
        Shelf_Give(s, piece);
        return 0;
    }
    *samples = p->samples;
    return p->layer[layer];
}

void Shelf_Give(Shelf *s, int piece)
{
    atomic_fetch_sub(&s->on[piece].state, 1);
}

int Shelf_Ready(const Shelf *s, int piece)
{
    return atomic_load(&s->on[piece].state) >= READY;
}

void Shelf_Stop(Shelf *s)
{
    atomic_store(&s->stop, 1);
}

void Shelf_Close(Shelf *s)
{
    int i;

    for (i = 0; i < s->pieces; i++) Clear(&s->on[i]);
    Studio_Close(s->studio);
    s->studio = 0;
}
