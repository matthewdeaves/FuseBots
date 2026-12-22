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

static void SpanOf(const FramePlan *p, const PlanSprite *q, PlanSpan *s)
{
    short l = q->x, t = q->y;
    short r = (short)(l + q->w), b = (short)(t + q->h);
    unsigned char c1, r1;

    if (p->tile <= 0 || r <= 0 || b <= 0 || !q->w || !q->h
        || l >= PIXELS || t >= PIXELS) {
        s->r0 = 1;
        s->r1 = 0;
        s->c0 = 1;
        s->c1 = 0;
        return;
    }
    s->c0 = l > 0 ? gTileOf[l] : 0;
    s->r0 = t > 0 ? gTileOf[t] : 0;
    c1 = gTileOf[r > PIXELS ? PIXELS - 1 : r - 1];
    r1 = gTileOf[b > PIXELS ? PIXELS - 1 : b - 1];
    s->c1 = c1 < p->cols ? c1 : (unsigned char)(p->cols - 1);
    s->r1 = r1 < p->rows ? r1 : (unsigned char)(p->rows - 1);
}

static void MarkSpan(FramePlan *p, const PlanSpan *s)
{
    short c, r;

    for (r = s->r0; r <= s->r1; r++) {
        unsigned char *row = p->dirty[r];
        for (c = s->c0; c <= s->c1; c++) row[c] = 1;
    }
}

static int SpanDirty(const FramePlan *p, const PlanSpan *s)
{
    short c, r;

    for (r = s->r0; r <= s->r1; r++) {
        const unsigned char *row = p->dirty[r];
        for (c = s->c0; c <= s->c1; c++)
            if (row[c]) return 1;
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
}

void Plan_Add(FramePlan *p, const PlanSprite *sprite)
{
    short i = p->count;

    if (i >= PLAN_SPRITES) return;
    if (p->tile != gTileFor && p->tile > 0) FillTileOf(p->tile);
    p->list[p->now][i] = *sprite;
    SpanOf(p, sprite, &p->span[p->now][i]);
    p->count = (short)(i + 1);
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

/* Pairs with last frame's, keeping the order, so that two that swapped
 * places in it count as changed: each takes the first like it that comes
 * after the last one paired. Those passed over are gone. Last frame's are
 * chained by what they look like, so that none is searched for in vain. */
static void Pair(FramePlan *p)
{
    static short head[BUCKETS], chain[PLAN_SPRITES];
    const PlanSprite *cur = p->list[p->now];
    const PlanSprite *prev = p->list[p->now ^ 1];
    const PlanSpan *was = p->span[p->now ^ 1];
    short i, j, k, b, next = 0;     /* first of last frame's not yet paired */

    memset(head, 0xFF, sizeof(head));                   /* all -1 */
    for (j = (short)(p->prevCount - 1); j >= 0; j--) {
        b = Bucket(&prev[j]);
        chain[j] = head[b];
        head[b] = j;
    }
    for (i = 0; i < p->count; i++) {
        b = Bucket(&cur[i]);
        for (j = head[b]; j >= 0 && j < next; j = chain[j]) {
        }
        head[b] = j;                        /* next only grows */
        for (k = j; k >= 0 && !Same(&cur[i], &prev[k]); k = chain[k]) {
        }
        if (k >= 0) {
            while (next < k) MarkSpan(p, &was[next++]);         /* gone */
            next++;
            p->draw[i] = 0;
        } else {
            MarkSpan(p, &p->span[p->now][i]);                   /* new */
            p->draw[i] = 1;
        }
    }
    while (next < p->prevCount) MarkSpan(p, &was[next++]);
}

void Plan_Resolve(FramePlan *p)
{
    const PlanSpan *s = p->span[p->now];
    short i;
    int again;

    Pair(p);
    /* whatever stands on a tile to be restored is drawn again, and so its
     * own tiles are restored too */
    do {
        again = 0;
        for (i = 0; i < p->count; i++) {
            if (p->draw[i] || !SpanDirty(p, &s[i])) continue;
            p->draw[i] = 1;
            MarkSpan(p, &s[i]);
            again = 1;
        }
    } while (again);
}

const PlanSprite *Plan_Sprites(const FramePlan *p)
{
    return p->list[p->now];
}

void Plan_End(FramePlan *p)
{
    memset(p->dirty, 0, sizeof(p->dirty));
    p->prevCount = p->count;
    p->count = 0;
    p->now ^= 1;
}
