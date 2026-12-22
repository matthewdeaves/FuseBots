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
#define BUCKETS     128     /* for finding last frame's sprites */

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

/* The same for a sprite that hangs over an edge, or is outside. */
static void SpanCut(const FramePlan *p, const PlanSprite *q, PlanSpan *s)
{
    Span f;

    if (!Tiles(p, q->x, q->y, (short)(q->x + q->w), (short)(q->y + q->h), &f)) {
        f.c0 = f.r0 = 1;
        f.c1 = f.r1 = 0;
    }
    s->c0 = (unsigned char)f.c0;
    s->r0 = (unsigned char)f.r0;
    s->c1 = (unsigned char)f.c1;
    s->r1 = (unsigned char)f.r1;
}

static void SpanOf(const FramePlan *p, const PlanSprite *q, PlanSpan *s)
{
    short l = q->x, t = q->y;
    short r = (short)(l + q->w), b = (short)(t + q->h);

    if (l < 0 || t < 0 || r > p->wide || b > p->high || !q->w || !q->h) {
        SpanCut(p, q, s);
        return;
    }
    s->c0 = gTileOf[l];             /* nearly all of them */
    s->r0 = gTileOf[t];
    s->c1 = gTileOf[r - 1];
    s->r1 = gTileOf[b - 1];
}

/* TRUE when that makes a tile dirty that was not. */
static int MarkSpan(FramePlan *p, const PlanSpan *s)
{
    unsigned char *row = p->dirty[s->r0];
    short c, r, fresh = 0;

    for (r = s->r0; r <= s->r1; r++) {
        for (c = s->c0; c <= s->c1; c++) {
            if (!row[c]) {
                row[c] = 1;
                fresh = 1;
            }
        }
        row += MAX_GRID_COLS;
    }
    return fresh;
}

static int SpanDirty(const FramePlan *p, const PlanSpan *s)
{
    const unsigned char *row = p->dirty[s->r0];
    short c, r;

    for (r = s->r0; r <= s->r1; r++) {
        for (c = s->c0; c <= s->c1; c++)
            if (row[c]) return 1;
        row += MAX_GRID_COLS;
    }
    return 0;
}

void Plan_Reset(FramePlan *p)
{
    memset(p->dirty, 1, sizeof(p->dirty));
    memset(p->over, 0, sizeof(p->over));
    p->count = 0;
    p->prevCount = 0;
    p->hudValid = 0;
    p->fullPresent = 1;
}

void Plan_MarkArea(FramePlan *p, short l, short t, short r, short b)
{
    Span s;
    short c, row;

    if (!Tiles(p, l, t, r, b, &s)) return;
    for (row = s.r0; row <= s.r1; row++)
        for (c = s.c0; c <= s.c1; c++) p->dirty[row][c] = p->over[row][c] = 1;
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
    unsigned char *dirty = p->dirty[0], *over = p->over[0];
    short c, r, cols = p->cols;

    /* only Cover() sets `over`, inside cols and rows, and most of it is
     * clear: walking pointers costs a fraction of indexing both arrays */
    for (r = p->rows; r > 0; r--) {
        for (c = 0; c < cols; c++) {
            if (over[c]) {
                dirty[c] = 1;
                over[c] = 0;
            }
        }
        dirty += MAX_GRID_COLS;
        over += MAX_GRID_COLS;
    }
    p->count = 0;
    p->next = p->list[p->now];
    p->nextSpan = p->span[p->now];
    if (p->tile != gTileFor && p->tile > 0) FillTileOf(p->tile);
    p->wide = p->tile > 0 ? (short)(cols * p->tile) : 0;
    if (p->wide > PIXELS) p->wide = 0;  /* past the table: the slow way */
    p->high = p->tile > 0 ? (short)(p->rows * p->tile) : 0;
    if (p->high > PIXELS) p->high = 0;
}

void Plan_Added(FramePlan *p)
{
    if (p->count >= PLAN_SPRITES - 1) return;
    SpanOf(p, p->next, p->nextSpan);
    p->next++;
    p->nextSpan++;
    p->count++;
}

static int Same(const PlanSprite *a, const PlanSprite *b)
{
    return a->x == b->x && a->y == b->y && a->col == b->col
        && a->row == b->row && a->which == b->which
        && a->w == b->w && a->h == b->h;
}

static short Bucket(const PlanSprite *q)
{
    return (short)((q->x ^ (q->y << 2) ^ (q->col << 4) ^ q->which)
                   & (BUCKETS - 1));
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

/* Pairs with last frame's, keeping the order, so that two that swapped
 * places in it count as changed: each takes the first like it that comes
 * after the last one paired. Those passed over are gone. Most often that is
 * the very next one; only when it is not are last frame's chained, so that
 * none is searched for in vain. */
static void Pair(FramePlan *p)
{
    const PlanSprite *q = p->list[p->now];
    const PlanSprite *prev = p->list[p->now ^ 1];
    const PlanSpan *was = p->span[p->now ^ 1], *is = p->span[p->now];
    unsigned char *draw = p->draw;
    short left, k, next = 0;        /* first of last frame's not yet paired */
    short prevCount = p->prevCount, chained = 0;

    for (left = p->count; left > 0; left--, q++, is++) {
        if (next < prevCount && Same(q, &prev[next])) {
            next++;
            *draw++ = 0;
            continue;
        }
        if (!chained) Chain(prev, next, prevCount);
        chained = 1;
        k = Find(prev, q, next);
        if (k >= 0) {
            while (next < k) MarkSpan(p, &was[next++]);         /* gone */
            next++;
            *draw++ = 0;
        } else {
            MarkSpan(p, is);                                    /* new */
            *draw++ = 1;
        }
    }
    while (next < prevCount) MarkSpan(p, &was[next++]);
}

void Plan_Resolve(FramePlan *p)
{
    const PlanSpan *s;
    unsigned char *draw;
    short left;
    int again;

    Pair(p);
    /* whatever stands on a tile to be restored is drawn again, and so its
     * own tiles are restored too, which may be under yet another */
    do {
        again = 0;
        draw = p->draw;
        s = p->span[p->now];
        for (left = p->count; left > 0; left--, draw++, s++) {
            if (*draw || !SpanDirty(p, s)) continue;
            *draw = 1;
            if (MarkSpan(p, s)) again = 1;
        }
    } while (again);
}

const PlanSprite *Plan_Sprites(const FramePlan *p)
{
    return p->list[p->now];
}

void Plan_End(FramePlan *p)
{
    memset(p->dirty, 0, (size_t)(p->rows * MAX_GRID_COLS));
    p->prevCount = p->count;
    p->count = 0;
    p->now ^= 1;
}
