/*
 * frameplan.c -- See frameplan.h.
 */
#include "frameplan.h"
#include <string.h>

typedef struct { short c0, r0, c1, r1; } Span;

/* The tiles a rectangle of field pixels touches; FALSE when it is outside. */
static int Tiles(const FramePlan *p, short l, short t, short r, short b,
                 Span *s)
{
    if (p->tile <= 0 || r <= 0 || b <= 0 || r <= l || b <= t) return 0;
    s->c0 = (short)(l > 0 ? l / p->tile : 0);
    s->r0 = (short)(t > 0 ? t / p->tile : 0);
    s->c1 = (short)((r - 1) / p->tile);
    s->r1 = (short)((b - 1) / p->tile);
    if (s->c1 >= p->cols) s->c1 = (short)(p->cols - 1);
    if (s->r1 >= p->rows) s->r1 = (short)(p->rows - 1);
    return s->c0 <= s->c1 && s->r0 <= s->r1;
}

/* A sprite's span is needed several times a frame, and a 68000 divides
 * slowly: the tile of each field pixel is looked up instead. */
#define PIXELS      1024    /* wider than any field */
#define BUCKETS     64      /* for finding last frame's sprites */

static unsigned char gTileOf[PIXELS];
static short gTileFor = 0;          /* the tile size gTileOf is for */

static void FillTileOf(short tile)
{
    short x, c = 0, n = 0;

    for (x = 0; x < PIXELS; x++) {
        gTileOf[x] = (unsigned char)(c < 255 ? c : 255);
        if (++n == tile) {
            n = 0;
            c++;
        }
    }
    gTileFor = tile;
}

/* kUpTo[c]: columns 0 to c - 1. A 68000 shifts a bit at a time. */
static const TileBits kUpTo[MAP_COLS + 1] = {
    0x0000, 0x0001, 0x0003, 0x0007, 0x000F, 0x001F, 0x003F, 0x007F,
    0x00FF, 0x01FF, 0x03FF, 0x07FF, 0x0FFF, 0x1FFF, 0x3FFF, 0x7FFF
};

#define Columns(c0, c1) ((TileBits)(kUpTo[(c1) + 1] ^ kUpTo[c0]))

static void Rows(PlanSpan *s, short r0, short r1)
{
    s->at = (unsigned char)(r0 * 2);
    s->more = (unsigned char)(r1 - r0);
    if (s->more) s->cols |= PLAN_TALL;
}

/* The first of a span's rows. */
#define FIRST(dirty, s) ((dirty) + ((s)->at >> 1))

/* The same for a sprite that hangs over an edge, or is outside. */
static void SpanCut(const FramePlan *p, const PlanSprite *q, PlanSpan *s)
{
    Span f;

    s->cols = 0;
    s->at = s->more = 0;
    if (!Tiles(p, q->x, q->y, (short)(q->x + q->w), (short)(q->y + q->h), &f))
        return;
    s->cols = Columns(f.c0, f.c1);
    Rows(s, f.r0, f.r1);
}

static void SpanOf(const FramePlan *p, const PlanSprite *q, PlanSpan *s)
{
    short l = q->x, t = q->y;
    short r = (short)(l + q->w), b = (short)(t + q->h);

    if (l < 0 || t < 0 || r > p->wide || b > p->high || !q->w || !q->h) {
        SpanCut(p, q, s);
        return;
    }
    s->cols = Columns(gTileOf[l], gTileOf[r - 1]);  /* nearly all of them */
    Rows(s, gTileOf[t], gTileOf[b - 1]);
}

/* TRUE when that makes a tile dirty that was not. */
/* cppcheck-suppress constParameterPointer; row writes into it */
static int MarkSpan(FramePlan *p, const PlanSpan *s)
{
    TileBits *row = FIRST(p->dirty, s);
    TileBits cols = (TileBits)(s->cols & ~PLAN_TALL), fresh = 0;
    short r;

    for (r = s->more; r >= 0; r--, row++) {
        fresh |= (TileBits)(cols & ~*row);
        *row |= cols;
    }
    return fresh != 0;
}

static int SpanDirty(const FramePlan *p, const PlanSpan *s)
{
    const TileBits *row = FIRST(p->dirty, s);
    TileBits cols = (TileBits)(s->cols & ~PLAN_TALL);
    short r;

    for (r = s->more; r >= 0; r--) {
        if (*row++ & cols) return 1;
    }
    return 0;
}

void Plan_Reset(FramePlan *p)
{
    short r;

    for (r = 0; r < MAX_GRID_ROWS; r++) p->dirty[r] = kUpTo[p->cols];
    memset(p->over, 0, sizeof(p->over));
    p->prevCount = 0;
    p->hudValid = 0;
    p->fullPresent = 1;
}

void Plan_MarkArea(FramePlan *p, short l, short t, short r, short b)
{
    Span s;
    TileBits cols;
    short row;

    if (!Tiles(p, l, t, r, b, &s)) return;
    cols = Columns(s.c0, s.c1);
    for (row = s.r0; row <= s.r1; row++) {
        p->dirty[row] |= cols;
        p->over[row] |= cols;
    }
}

void Plan_Cover(FramePlan *p)
{
    Plan_MarkArea(p, 0, 0, (short)(p->cols * p->tile),
                  (short)(p->rows * p->tile));
    p->hudValid = 0;
    p->fullPresent = 1;
}

void Plan_Begin(FramePlan *p)
{
    short r;

    for (r = 0; r < p->rows; r++) {
        p->dirty[r] |= p->over[r];
        p->over[r] = 0;
    }
    p->count = 0;
    p->next = p->list[p->now];
    if (p->tile != gTileFor && p->tile > 0) FillTileOf(p->tile);
    p->wide = (short)(p->cols * p->tile);
    if (p->wide > PIXELS) p->wide = 0;  /* past the table: the slow way */
    p->high = (short)(p->rows * p->tile);
    if (p->high > PIXELS) p->high = 0;
}

/* Asked for every sprite in every frame. */
#ifdef __GNUC__
typedef unsigned int __attribute__((may_alias, aligned(2))) Four;

static int Same(const PlanSprite *a, const PlanSprite *b)
{
    const Four *p = (const Four *)a, *q = (const Four *)b;

    return p[0] == q[0] && p[1] == q[1] && a->row == b->row;
}

/* Of the same size there too. */
static int SamePlace(const PlanSprite *a, const PlanSprite *b)
{
    return *(const Four *)a == *(const Four *)b && a->w == b->w
        && a->h == b->h;
}
#else
static int Same(const PlanSprite *a, const PlanSprite *b)
{
    return a->x == b->x && a->y == b->y && a->col == b->col
        && a->row == b->row && a->which == b->which
        && a->w == b->w && a->h == b->h;
}

static int SamePlace(const PlanSprite *a, const PlanSprite *b)
{
    return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
}
#endif

/* From the same sheet and less than a tile away: a thing that moved. Two
 * things of one sheet stand a tile apart, or both move. */
static int Moved(const PlanSprite *a, const PlanSprite *b, short tile)
{
    short dx = (short)(a->x - b->x), dy = (short)(a->y - b->y);

    return a->which == b->which && dx < tile && dx > -tile
        && dy < tile && dy > -tile;
}

/* Most stand on a tile, 24 or 32 pixels apart: the low bits say little. */
static short Bucket(const PlanSprite *q)
{
    unsigned short n = (unsigned short)q->y;

    n = (unsigned short)(n + (n << 2) + (unsigned short)q->x);
    n = (unsigned short)((n >> 3) + q->which + q->col);
    return (short)(n & (BUCKETS - 1));
}

static short gHead[BUCKETS], gChain[PLAN_SPRITES];

/* Chains last frame's sprites, from `from` on, by what they look like. */
static void Chain(const PlanSprite *prev, short from, short count)
{
    const PlanSprite *q = prev + count;
    short j, b;

    memset(gHead, 0xFF, sizeof(gHead));                 /* all -1 */
    for (j = (short)(count - 1); j >= from; j--) {
        b = Bucket(--q);
        gChain[j] = gHead[b];
        gHead[b] = j;
    }
}

/* The first of last frame's like q, not before next; -1 if there is none. */
static short Find(const PlanSprite *prev, const PlanSprite *q, short next)
{
    short j, b = Bucket(q);

    for (j = gHead[b]; j >= 0 && j < next; j = gChain[j]) {
    }
    gHead[b] = j;                           /* next only grows */
    while (j >= 0 && !Same(q, &prev[j])) j = gChain[j];
    return j;
}

/* Where Pair() is: this frame's next sprite, the one of last frame's it is
 * held against, and the tiles of both. */
typedef struct {
    const PlanSprite *q, *like;
    PlanSpan *is;
    const PlanSpan *was;
} Place;

/* Steps over the sprites that are just as they were, n at most, whose tiles
 * stay too. Returns how many of the n are left. Two in three sprites of a
 * busy frame go this way. */
#if defined(__GNUC__) && defined(__mc68000__)
static __inline__ short Unchanged(Place *at, short n)
{
    n--;
    __asm__ volatile(
        "1: cmpm.l (%[q])+,(%[like])+\n\t"
        "bne.s 2f\n\t"
        "cmpm.l (%[q])+,(%[like])+\n\t"
        "bne.s 3f\n\t"
        "cmpm.w (%[q])+,(%[like])+\n\t"
        "bne.s 4f\n\t"
        "move.l (%[was])+,(%[is])+\n\t"
        "dbra %[n],1b\n\t"
        "bra.s 5f\n"
        "4: subq.l #2,%[q]\n\t"
        "subq.l #2,%[like]\n"
        "3: subq.l #4,%[q]\n\t"
        "subq.l #4,%[like]\n"
        "2: subq.l #4,%[q]\n\t"
        "subq.l #4,%[like]\n"
        "5:"
        : [q] "+a" (at->q), [like] "+a" (at->like), [is] "+a" (at->is),
          [was] "+a" (at->was), [n] "+d" (n)
        : : "cc", "memory");
    return (short)(n + 1);
}
typedef char SpriteTen[sizeof(PlanSprite) == 10 && sizeof(PlanSpan) == 4
                       ? 1 : -1];
#else
static short Unchanged(Place *at, short n)
{
    for (; n > 0 && Same(at->q, at->like); n--) {
        at->q++;
        at->like++;
        *at->is++ = *at->was++;
    }
    return n;
}
#endif

/* Pairs with last frame's, keeping the order, so that two that swapped
 * places in it count as changed: each takes the first like it that comes
 * after the last one paired. Those passed over are gone. One that shows
 * another picture in the same place takes the very next, and so does one
 * that moved. Only when none of it is so are last frame's chained: that
 * costs as much as pairing them all. */
static void Pair(FramePlan *p)
{
    const PlanSprite *prev = p->list[p->now ^ 1];
    short left = p->count, old = p->prevCount;  /* not yet paired */
    short n, k, next, chained = 0;
    Place at;

    at.q = p->list[p->now];
    at.like = prev;
    at.is = p->span[p->now];
    at.was = p->span[p->now ^ 1];
    memset(p->draw, 0, (size_t)left);
    for (;;) {
        n = left < old ? left : old;
        if (n > 0) {
            n = (short)(n - Unchanged(&at, n));
            left = (short)(left - n);
            old = (short)(old - n);
        }
        if (left == 0) break;
        if (old > 0 && SamePlace(at.q, at.like)) {
            *at.is = *at.was++;     /* the next picture of what was there */
            at.like++;
            old--;
        } else if (old > 0 && Moved(at.q, at.like, p->tile)) {
            MarkSpan(p, at.was++);
            at.like++;
            old--;
            SpanOf(p, at.q, at.is);
        } else {
            next = (short)(p->prevCount - old);
            if (!chained) Chain(prev, next, p->prevCount);
            chained = 1;
            k = Find(prev, at.q, next);
            if (k >= 0) {
                for (; next < k; next++) MarkSpan(p, at.was++);     /* gone */
                at.like = prev + k;
                old = (short)(p->prevCount - k);
                continue;                   /* and these two are the same */
            }
            SpanOf(p, at.q, at.is);                                 /* new */
        }
        MarkSpan(p, at.is);
        p->draw[p->count - left] = 1;
        left--;
        at.q++;
        at.is++;
    }
    for (; old > 0; old--) MarkSpan(p, at.was++);
}

/* Steps over the sprites that need no second look, n at most: those to be
 * drawn anyway, and those on one row of tiles none of which is dirty. Returns
 * how many of the n are left: the first of them may be on a dirty tile. */
#if defined(__GNUC__) && defined(__mc68000__)
static __inline__ short NoLook(const TileBits *dirty,
                               const unsigned char **draw,
                               const PlanSpan **s, short n)
{
    unsigned int span;
    unsigned short row;

    n--;
    __asm__ volatile(
        "1: tst.b (%[draw])+\n\t"
        "beq.s 3f\n\t"
        "addq.l #4,%[s]\n"
        "2: dbra %[n],1b\n\t"
        "bra.s 5f\n"
        "3: move.l (%[s])+,%[span]\n\t"
        "bmi.s 4f\n\t"
        "move.w 0(%[dirty],%[span].w),%[row]\n\t"
        "swap %[span]\n\t"
        "and.w %[span],%[row]\n\t"
        "beq.s 2b\n"
        "4: subq.l #1,%[draw]\n\t"
        "subq.l #4,%[s]\n"
        "5:"
        : [draw] "+a" (*draw), [s] "+a" (*s), [n] "+d" (n),
          [span] "=&d" (span), [row] "=&d" (row)
        : [dirty] "a" (dirty)
        : "cc", "memory");
    return (short)(n + 1);
}
#else
static short NoLook(const TileBits *dirty, const unsigned char **draw,
                    const PlanSpan **s, short n)
{
    for (; n > 0; n--, (*draw)++, (*s)++) {
        if (**draw) continue;
        if (((*s)->cols & PLAN_TALL) || (*FIRST(dirty, *s) & (*s)->cols)) break;
    }
    return n;
}
#endif

void Plan_Resolve(FramePlan *p)
{
    const PlanSpan *s;
    const unsigned char *draw;
    short n, end, last = p->count;

    Pair(p);
    /* whatever stands on a tile to be restored is drawn again, and so its
     * own tiles are restored too, which may be under yet another: under one
     * before it, for which there is another turn, up to the last that did
     * so and on to the end only when it finds one more */
    do {
        n = end = last;
        last = 0;
        draw = p->draw;
        s = p->span[p->now];
        while (n > 0 && (n = NoLook(p->dirty, &draw, &s, n)) > 0) {
            if (SpanDirty(p, s)) {
                p->draw[end - n] = 1;
                if (MarkSpan(p, s)) {
                    last = (short)(end - n);
                    n = (short)(n + p->count - end);
                    end = p->count;
                }
            }
            n--;
            draw++;
            s++;
        }
    } while (last > 0);
}

const PlanSprite *Plan_Sprites(const FramePlan *p)
{
    return p->list[p->now];
}

void Plan_End(FramePlan *p)
{
    memset(p->dirty, 0, sizeof(p->dirty));
    p->prevCount = p->count;
    p->now ^= 1;
}
